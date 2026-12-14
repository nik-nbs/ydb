#pragma once

#include "defs.h"
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_idx.h>
#include <ydb/core/blobstorage/vdisk/hulldb/barriers/barriers_public.h>
#include "hull_ds_all_snap.h"

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // NOTES: include this file if you want to change VDisk Local DB (Hull)
    //        datastructures; for read-only scenarios include hull_ds_all_snap.h
    //        only
    ////////////////////////////////////////////////////////////////////////////

    ////////////////////////////////////////////////////////////////////////////
    // Sst (string sorted table) types for LogoBlobs, Blocks, Barriers
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    using TLogoBlobsSst = TLevelSegment<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
    using TBlocksSst = TLevelSegment<TKeyBlock, TMemRecBlock>;
    using TBarriersSst = NBarriers::TBarriersSst;

    template <class TSstIndex>
    using TLogoBlobsSstPtr = TIntrusivePtr<TLogoBlobsSst<TSstIndex>>;
    using TBlocksSstPtr = TIntrusivePtr<TBlocksSst>;
    using TBarriersSstPtr = TIntrusivePtr<TBarriersSst>;

    ////////////////////////////////////////////////////////////////////////////
    // DS (data structure) types for LogoBlobs, Blocks, Barriers
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    using TLogoBlobsDs = TLevelIndex<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
    using TBlocksDs = TLevelIndex<TKeyBlock, TMemRecBlock>;
    using TBarriersDs = NBarriers::TBarriersDs;

    ////////////////////////////////////////////////////////////////////////////
    // Batch update for fresh DS
    ////////////////////////////////////////////////////////////////////////////
    using TFreshAppendixLogoBlobs = TFreshAppendix<TKeyLogoBlob, TMemRecLogoBlob>;
    using TFreshAppendixBlocks = TFreshAppendix<TKeyBlock, TMemRecBlock>;
    using TFreshAppendixBarriers = TFreshAppendix<TKeyBarrier, TMemRecBarrier>;

    struct TFreshBatch {
        std::shared_ptr<TFreshAppendixLogoBlobs> LogoBlobs;
        std::shared_ptr<TFreshAppendixBlocks> Blocks;
        std::shared_ptr<TFreshAppendixBarriers> Barriers;

        bool IsReady() const { return LogoBlobs || Blocks || Barriers; }
        void Clear() {
            LogoBlobs.reset();
            Blocks.reset();
            Barriers.reset();
        }
        ui64 GetRecords() const {
            return (LogoBlobs ? LogoBlobs->GetSize() : 0)
                + (Blocks ? Blocks->GetSize() : 0) + (Barriers ? Barriers->GetSize() : 0);
        }
    };

    ////////////////////////////////////////////////////////////////////////////
    // THullDsBase
    // The databases whose SST index form does not depend on the VDisk: per-database hull actors and caches
    // only need these and the context
    ////////////////////////////////////////////////////////////////////////////
    struct THullDsBase : public TThrRefBase {
        TIntrusivePtr<THullCtx> HullCtx;
        TIntrusivePtr<TBlocksDs> Blocks;
        TIntrusivePtr<TBarriersDs> Barriers;

        explicit THullDsBase(TIntrusivePtr<THullCtx> hullCtx)
            : HullCtx(std::move(hullCtx))
        {}
    };

    ////////////////////////////////////////////////////////////////////////////
    // THullDs
    // Union of all data structure types
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    struct THullDs : public THullDsBase {
        TIntrusivePtr<TLogoBlobsDs<TSstIndex>> LogoBlobs;

        explicit THullDs(TIntrusivePtr<THullCtx> hullCtx)
            : THullDsBase(std::move(hullCtx))
        {}

        ui64 GetFirstLsnToKeep() const {
            ui64 logoBlobLsn = LogoBlobs->GetFirstLsnToKeep();
            ui64 blocksLsn = Blocks->GetFirstLsnToKeep();
            ui64 barriersLsn = Barriers->GetFirstLsnToKeep();
            return Min(logoBlobLsn, Min(blocksLsn, barriersLsn));
        }

        inline TSatisfactionRank GetSatisfactionRank(EHullDbType t, ESatisfactionRankType s) const {
            switch (t) {
                case EHullDbType::LogoBlobs:    return LogoBlobs->GetSatisfactionRank(s);
                case EHullDbType::Blocks:       return Blocks->GetSatisfactionRank(s);
                case EHullDbType::Barriers:     return Barriers->GetSatisfactionRank(s);
                default:                        Y_ABORT("Unexpected t=%d", int(t));
            }
        }

        THullDsSnap<TSstIndex> GetSnapshot(TActorSystem *as) const {
            return THullDsSnap<TSstIndex> {
                HullCtx,
                LogoBlobs->GetSnapshot(as),
                Blocks->GetSnapshot(as),
                Barriers->GetSnapshot(as)
            };
        }

        THullQuerySnap<TSstIndex> GetQuerySnapshot(TActorSystem* as) const {
            return {LogoBlobs->GetSnapshot(as), Barriers->GetMemViewSnapshot()};
        }

        THullDsSnap<TSstIndex> GetIndexSnapshot() const {
            return THullDsSnap<TSstIndex> {
                HullCtx,
                LogoBlobs->GetIndexSnapshot(),
                Blocks->GetIndexSnapshot(),
                Barriers->GetIndexSnapshot()
            };
        }
    };

} // NKikimr

