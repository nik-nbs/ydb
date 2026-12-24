#pragma once

#include "defs.h"
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullds_glue.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_logoblob.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_barrier.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_block.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_rec.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/blobstorage_hullstorageratio.h>
#include <ydb/core/blobstorage/vdisk/protos/events.pb.h>
#include "hullds_fwd.h"
#include "hullds_sst_split.h"
#include "hullds_sst_steplow.h"
#include "hullds_sst_packed.h"
#include <util/generic/set.h>
#include <optional>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // An SST index form is built once from the SST's linear index and is immutable afterwards. It provides:
    //   TForm(const TMemoryConsumer&, TTrackableVector<TRec>&& linearIndex)
    //   Elements(), FirstKey(), LastKey(), Save(TTrackableVector<TRec>*)
    //   TIterator: default-constructible (invalid), TIterator(const TForm*), Valid/Next/Prev/GetCurKey/GetMemRec/
    //              SeekToFirst/SeekToLast/Seek/operator==
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // TFlatSstIndex -- the linear index as is; the only form of the Blocks and Barriers SSTs
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TKey, class TMemRec>
    struct TFlatSstIndex {
        using TRec = TIndexRecord<TKey, TMemRec>;

        TTrackableVector<TRec> Recs;

        TFlatSstIndex(const TMemoryConsumer& /*consumer*/, TTrackableVector<TRec>&& linearIndex)
            : Recs(std::move(linearIndex))
        {
            Recs.shrink_to_fit();
        }

        ui64 Elements() const {
            return Recs.size();
        }

        TKey FirstKey() const {
            return Recs.front().GetKey();
        }

        TKey LastKey() const {
            return Recs.back().GetKey();
        }

        void Save(TTrackableVector<TRec>* linearIndex) const {
            linearIndex->assign(Recs.begin(), Recs.end());
        }

        class TIterator;
    };

    // The default form per key type; LogoBlobs have none (see hullds_fwd.h).
    template <class TKey, class TMemRec>
    struct TSstIndexTraits {
        using TIndex = TFlatSstIndex<TKey, TMemRec>;
    };

    template <>
    struct TSstIndexTraits<TKeyLogoBlob, TMemRecLogoBlob> {};

    // The form of the SST index of database TKey in a VDisk instantiated with LogoBlob SST index form TLogoBlobSstIndex
    template <class TKey, class TMemRec, class TLogoBlobSstIndex>
    struct TDbSstIndexTraits {
        using TIndex = TDefaultSstIndex<TKey, TMemRec>;
    };

    template <class TLogoBlobSstIndex>
    struct TDbSstIndexTraits<TKeyLogoBlob, TMemRecLogoBlob, TLogoBlobSstIndex> {
        using TIndex = TLogoBlobSstIndex;
    };

    template <class TKey, class TMemRec, class TLogoBlobSstIndex>
    using TDbSstIndex = typename TDbSstIndexTraits<TKey, TMemRec, TLogoBlobSstIndex>::TIndex;

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // TLevelSegment
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    template <class TKey, class TMemRec, class TSstIndex>
    struct TLevelSegment : public TThrRefBase {
        typedef TLevelSegment<TKey, TMemRec, TSstIndex> TThis;
        using TKeyType = TKey;
        using TMemRecType = TMemRec;
        using TRec = TIndexRecord<TKey, TMemRec>;
        using TIndex = TSstIndex;
        struct TLevelSstPtr {
            ui32 Level = 0;
            TIntrusivePtr<TThis> SstPtr;

            TLevelSstPtr() = default;
            TLevelSstPtr(ui32 level, const TIntrusivePtr<TThis> &sstPtr)
                : Level(level)
                , SstPtr(sstPtr)
            {}

            bool operator < (const TLevelSstPtr &x) const {
                return (Level < x.Level) || (Level == x.Level && LessAtSameLevel(x));
            }

            bool IsSameSst(const TLevelSstPtr &x) const {
                bool equal = SstPtr.Get() == x.SstPtr.Get();
                Y_ABORT_UNLESS(!equal || (equal && Level == x.Level));
                return equal;
            }

            TString ToString() const {
                return Sprintf("[%u %u (%s-%s)]", Level, SstPtr->GetFirstLsn(), SstPtr->FirstKey().ToString().data(), SstPtr->LastKey().ToString().data());
            }

        private:
            bool LessAtSameLevel(const TLevelSstPtr &x) const {
                if (Level == 0) {
                    Y_ABORT_UNLESS(SstPtr->VolatileOrderId != 0 && x.SstPtr->VolatileOrderId != 0);
                    // unordered level, compare by VolatileOrderId that grows sequentially
                    return SstPtr->VolatileOrderId < x.SstPtr->VolatileOrderId;
                } else {
                    // sorted level, compare by key
                    return SstPtr->FirstKey() < x.SstPtr->FirstKey();
                }
            }
        };

        const TMemoryConsumer IndexConsumer;
        // In-memory index: empty until LoadLinearIndex builds it. The form is immutable, so loading replaces it.
        std::optional<const TIndex> Index;
        TDiskPart LastPartAddr; // tail of reverted list of parts (on disk)
        TTrackableVector<TDiskPart> LoadedOutbound;
        TIdxDiskPlaceHolder::TInfo Info;
        TVector<ui32> AllChunks;    // all chunk ids that store index and data for this segment
        TDiskPart HeapStripe; // non-empty if this SST lives in the stripe heap
        std::vector<TDiskPart> IndexParts; // index part locations; the first one is 'placeholder', stored as LastPartAddr
        NHullComp::TSstRatioThreadSafeHolder StorageRatio;
        // Every Sst has unique id
        ui64 AssignedSstId = 0;
        // Every Sst at Level 0 has volatile growing id
        ui64 VolatileOrderId = 0;

        TLevelSegment(TVDiskContextPtr vctx)
            : IndexConsumer(vctx->SstIndex)
            , LastPartAddr()
            , LoadedOutbound(TMemoryConsumer(vctx->SstIndex))
            , Info()
            , AllChunks()
            , StorageRatio()
        {
            ResetIndex();
        }

        TLevelSegment(TVDiskContextPtr vctx, const TDiskPart &addr)
            : IndexConsumer(vctx->SstIndex)
            , LastPartAddr(addr)
            , LoadedOutbound(TMemoryConsumer(vctx->SstIndex))
            , Info()
            , AllChunks()
            , StorageRatio()
        {
            Y_DEBUG_ABORT_UNLESS(!addr.Empty());
            ResetIndex();
        }

        TLevelSegment(TVDiskContextPtr vctx, const NKikimrVDiskData::TDiskPart &pb)
            : IndexConsumer(vctx->SstIndex)
            , LastPartAddr(pb)
            , LoadedOutbound(TMemoryConsumer(vctx->SstIndex))
            , Info()
            , AllChunks()
            , StorageRatio()
        {
            // HeapStripe is not stored: it is derived from chunk ownership by ResolveHeapStripe() once the huge
            // keeper has been recovered
            ResetIndex();
        }

        bool IsLoaded() const {
            return Index->Elements() != 0;
        }

        ui64 Elements() const {
            Y_DEBUG_ABORT_UNLESS(IsLoaded());
            return Index->Elements();
        }

        // Called once, before any iterator is created: TMemIterator binds to the index.
        void LoadLinearIndex(TTrackableVector<TRec> linearIndex) {
            Y_ABORT_UNLESS(!IsLoaded(), "SST index is loaded twice");
            Index.emplace(IndexConsumer, std::move(linearIndex));
        }

        void SaveLinearIndex(TTrackableVector<TRec>* linearIndex) const {
            Index->Save(linearIndex);
        }

        // A stripe-backed SST is written as a single index part filling its whole stripe, so the stripe extent is
        // just the SST address. Ownership of the chunk is what tells the two kinds of SST apart.
        void ResolveHeapStripe(const THashSet<TChunkIdx>& stripeChunks) {
            HeapStripe = stripeChunks.contains(LastPartAddr.ChunkIdx) ? LastPartAddr : TDiskPart();
        }

        const TDiskPart &GetEntryPoint() const {
            return LastPartAddr;
        }

        void SetAddr(const TDiskPart &addr) {
            LastPartAddr = addr;
        }

        const TDiskPart *GetOutbound() const {
            return LoadedOutbound.data();
        }

        // Count everything as live until the selector checks this SST against the current index.
        void ResetStorageRatio() {
            auto ratio = MakeIntrusive<NHullComp::TSstRatio>();
            ratio->IndexItemsTotal = ratio->IndexItemsKeep = Info.Items;
            ratio->IndexBytesTotal = ratio->IndexBytesKeep = Info.IdxTotalSize;
            ratio->InplacedDataTotal = ratio->InplacedDataKeep = Info.InplaceDataTotalSize;
            ratio->HugeDataTotal = ratio->HugeDataKeep = Info.HugeDataTotalSize;
            StorageRatio.Set(ratio, TInstant::Zero());
        }

        TString ChunksToString() const {
            TStringStream str;
            for (auto x : AllChunks) {
                str << x << " ";
            }
            return str.Str();
        }

        void SerializeToProto(NKikimrVDiskData::TDiskPart &pb) const {
            LastPartAddr.SerializeToProto(pb);
        }

        // Every huge blob this SST references. Chunk ownership and stripe extents are both derived from this one
        // traversal, so the set of chunks the hull claims can never disagree with the extents it keeps alive.
        template<typename TCallback>
        void ForEachHugeBlob(TCallback&& callback) const {
            TDiskDataExtractor extr;
            TMemIterator it(this);
            it.SeekToFirst();
            while (it.Valid()) {
                const TMemRec& memRec = it.GetMemRec();
                switch (memRec.GetType()) {
                    case TBlobType::HugeBlob:
                    case TBlobType::ManyHugeBlobs:
                        it.GetDiskData(&extr);
                        for (const TDiskPart *part = extr.Begin; part != extr.End; ++part) {
                            if (part->Size) {
                                Y_ABORT_UNLESS(part->ChunkIdx);
                                callback(*part);
                            }
                        }
                        extr.Clear();
                        break;

                    case TBlobType::MemBlob:
                    case TBlobType::DiskBlob:
                        break;
                }
                it.Next();
            }
        }

        void GetOwnedChunks(TSet<TChunkIdx>& chunks) const {
            // here we handle SST itself (index part) + any referenced data chunks
            for (TChunkIdx chunkIdx : AllChunks) {
                const bool inserted = chunks.insert(chunkIdx).second;
                // Heap-backed SSTs share the chunk with the stripe heap.
                Y_ABORT_UNLESS(inserted || !HeapStripe.Empty());
            }

            ForEachHugeBlob([&chunks](const TDiskPart& part) { chunks.insert(part.ChunkIdx); });
        }

        // Every extent of this SST that lives in the stripe heap: the huge blobs it points at, plus the stripe the
        // SST itself occupies. Must run after ResolveHeapStripe, which is what fills HeapStripe in.
        template<typename TCallback>
        void ForEachStripeExtent(const THashSet<TChunkIdx>& stripeChunks, TCallback&& callback) const {
            if (!HeapStripe.Empty()) {
                callback(HeapStripe);
            }
            ForEachHugeBlob([&](const TDiskPart& part) {
                if (stripeChunks.contains(part.ChunkIdx)) {
                    callback(part);
                }
            });
        }

        class TMemIterator;

    private:
        void ResetIndex() {
            Index.emplace(IndexConsumer, TTrackableVector<TRec>(TMemoryConsumer(IndexConsumer)));
        }

    public:
        ui64 GetFirstLsn() const { return Info.FirstLsn; }
        ui64 GetLastLsn() const { return Info.LastLsn; }
        TKey FirstKey() const {
            Y_DEBUG_ABORT_UNLESS(IsLoaded());
            return Index->FirstKey();
        }

        TKey LastKey() const {
            Y_DEBUG_ABORT_UNLESS(IsLoaded());
            return Index->LastKey();
        }

        // append cur seg chunk ids (index and data) to the vector
        void FillInChunkIds(TVector<ui32> &vec) const {
            if (!HeapStripe.Empty()) {
                return;
            }
            // copy chunks ids
            for (auto idx : AllChunks)
                vec.push_back(idx);
        }
        void OutputHtml(ui32 &index, ui32 level, IOutputStream &str, TIdxDiskPlaceHolder::TInfo &sum) const;

        void OutputProto(ui32 level, google::protobuf::RepeatedPtrField<NKikimrVDisk::LevelStat> *rows) const;
        // dump all accessible data
        void DumpAll(IOutputStream &str) const {
            str << "=== SST ===\n";
            // We can add dump of SST here to be more verbose
        }
        void Output(IOutputStream &str) const;

        class TBaseWriter;
        class TDataWriter;
        class TIndexBuilder;
        class TWriter;
    };

    extern template struct TLevelSegment<TKeyBarrier, TMemRecBarrier>;
    extern template struct TLevelSegment<TKeyBlock, TMemRecBlock>;

} // NKikimr
