#pragma once

#include "defs.h"

#include <ydb/core/blobstorage/vdisk/common/memusage.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_logoblob_index.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_rec.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    // TSplitLogoBlobSstIndex -- the LogoBlob SST index in two uncoded levels, Step split between them
    //
    // The layout of NLogoBlobIndex::TSplitIndex, which the packed fresh segments use too: a 20-byte high record per run of
    // records with the same TabletId, Channel, Generation and Step >> 8, and a 28-byte low record per blob.
    // It is the smallest uncoded form when a tablet writes many blobs to a channel within 256 steps, as DataShard does.
    ////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
    struct TSplitLogoBlobSstIndex {
        using TRec = TIndexRecord<TKeyLogoBlob, TMemRecLogoBlob>;

        NLogoBlobIndex::TSplitIndex Levels;

        TSplitLogoBlobSstIndex(const TMemoryConsumer& consumer, const TTrackableVector<TRec>& linearIndex)
            : Levels(consumer)
        {
            Levels.IndexHigh.reserve(linearIndex.size());
            Levels.IndexLow.reserve(linearIndex.size());
            for (const TRec& rec : linearIndex) {
                Levels.Append(rec.GetKey(), rec.GetMemRec());
            }
            Levels.IndexHigh.shrink_to_fit();
        }

        ui64 Elements() const {
            return Levels.IndexLow.size();
        }

        TKeyLogoBlob FirstKey() const;
        TKeyLogoBlob LastKey() const;
        void Save(TTrackableVector<TRec>* linearIndex) const;

        class TIterator;
    };

    ////////////////////////////////////////////////////////////////////////////
    // TSplitLogoBlobSstIndex::TIterator
    ////////////////////////////////////////////////////////////////////////////
    class TSplitLogoBlobSstIndex::TIterator : public NLogoBlobIndex::TSplitIndex::TIterator {
        using TBase = NLogoBlobIndex::TSplitIndex::TIterator;

    public:
        TIterator() = default;

        TIterator(const TSplitLogoBlobSstIndex* index)
            : TBase(&index->Levels)
        {}

        TKeyLogoBlob GetCurKey() const {
            return GetKey();
        }
    };

    inline TKeyLogoBlob TSplitLogoBlobSstIndex::FirstKey() const {
        TIterator it(this);
        it.SeekToFirst();
        return it.GetCurKey();
    }

    inline TKeyLogoBlob TSplitLogoBlobSstIndex::LastKey() const {
        TIterator it(this);
        it.SeekToLast();
        return it.GetCurKey();
    }

    inline void TSplitLogoBlobSstIndex::Save(TTrackableVector<TRec>* linearIndex) const {
        linearIndex->clear();
        linearIndex->reserve(Elements());
        TIterator it(this);
        for (it.SeekToFirst(); it.Valid(); it.Next()) {
            linearIndex->emplace_back(it.GetCurKey(), it.GetMemRec());
        }
    }

} // NKikimr
