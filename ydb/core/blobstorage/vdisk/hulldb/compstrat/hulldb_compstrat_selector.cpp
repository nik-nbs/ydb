#include "hulldb_compstrat_selector.h"
#include "hulldb_compstrat_balance.h"
#include "hulldb_compstrat_delsst.h"
#include "hulldb_compstrat_promote.h"
#include "hulldb_compstrat_ratio.h"
#include "hulldb_compstrat_space.h"
#include "hulldb_compstrat_squeeze.h"
#include "hulldb_compstrat_explicit.h"
#include "hulldb_compstrat_emergency.h"

#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_index_forms.h>

namespace NKikimr {
    namespace NHullComp {

        const ui64 TBoundaries::MaxPossibleDiskSize = ui64(16) << ui64(40);

        ///////////////////////////////////////////////////////////////////////////////////////
        // LogoBlobs
        ///////////////////////////////////////////////////////////////////////////////////////
        template <class TKey, class TMemRec, class TSstIndex>
        EAction TStrategy<TKey, TMemRec, TSstIndex>::SelectAction()
            requires std::is_same_v<TKey, TKeyLogoBlob>
        {
            EAction action = ActNothing;

            using TStrategyExplicit = NHullComp::TStrategyExplicit<TKey, TMemRec, TSstIndex>;
            using TStrategyBalance = NHullComp::TStrategyBalance<TKey, TMemRec, TSstIndex>;
            using TStrategyDelSst = NHullComp::TStrategyDelSst<TKey, TMemRec, TSstIndex>;
            using TStrategyFreeSpace = NHullComp::TStrategyFreeSpace<TKey, TMemRec, TSstIndex>;
            using TStrategyPromoteSsts = NHullComp::TStrategyPromoteSsts<TKey, TMemRec, TSstIndex>;
            using TStrategyStorageRatio = NHullComp::TStrategyStorageRatio<TKey, TMemRec, TSstIndex>;
            using TStrategySqueeze = NHullComp::TStrategySqueeze<TKey, TMemRec, TSstIndex>;
            using TStrategyEmergency = NHullComp::TStrategyEmergency<TKey, TMemRec, TSstIndex>;

            // calculate storage ratio and gather space consumption statistics
            Y_ABORT_UNLESS(BarriersMemViewSnap);
            auto barriersEssence = NGcOpt::TBarriersEssence::Create(HullCtx, std::move(*BarriersMemViewSnap));
            TStrategyStorageRatio(HullCtx, LevelSnap, std::move(barriersEssence), AllowGarbageCollection, Yield).Work();
            LevelSnap.FreshSnap.Destroy();

            // delete free ssts
            action = TStrategyDelSst(HullCtx, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to promote ssts on higher levels w/o merging
            action = TStrategyPromoteSsts(HullCtx, Params.Boundaries, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // compact explicitly defined SST's, if set
            action = TStrategyExplicit(HullCtx, Params, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to find what to compact based on levels balance (skipped in emergency mode;
            // even then Balance refuses jobs whose estimated output exceeds the free-chunk budget)
            if (!Params.EmergencyMode) {
                action = TStrategyBalance(HullCtx, Params, LevelSnap, Task, Ranks, Yield).Select();
                if (action != ActNothing) {
                    return action;
                }
            }

            // reclaim index chunks with a small, budgeted compaction
            action = TStrategyEmergency(HullCtx, Params, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to find what to compact based on storage consumption
            action = TStrategyFreeSpace(HullCtx, Params, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to squeeze if required
            if (Params.SqueezeBefore) {
                action = TStrategySqueeze(HullCtx, Params, LevelSnap, Task, Params.SqueezeBefore, Yield).Select();
                if (action != ActNothing) {
                    return action;
                }
            }
            return action;
        }

#define INSTANTIATE(TSstIndex) template class TStrategy<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
        VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

        ///////////////////////////////////////////////////////////////////////////////////////
        // Blocks
        ///////////////////////////////////////////////////////////////////////////////////////
        template <>
        EAction TStrategy<TKeyBlock, TMemRecBlock>::SelectAction() {
            using TStrategyBalance = ::NKikimr::NHullComp::TStrategyBalance<TKeyBlock, TMemRecBlock>;
            using TStrategyPromoteSsts = ::NKikimr::NHullComp::TStrategyPromoteSsts<TKeyBlock, TMemRecBlock>;

            EAction action = ActNothing;

            // try to promote ssts on higher levels w/o merging
            action = TStrategyPromoteSsts(HullCtx, Params.Boundaries, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // compact explicitly defined SST's, if set
            action = TStrategyExplicit(HullCtx, Params, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to find what to compact based on levels balance
            action = TStrategyBalance(HullCtx, Params, LevelSnap, Task, Ranks, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            return action;
        }

        ///////////////////////////////////////////////////////////////////////////////////////
        // Barriers
        ///////////////////////////////////////////////////////////////////////////////////////
        template <>
        EAction TStrategy<TKeyBarrier, TMemRecBarrier>::SelectAction() {
            using TStrategyBalance = ::NKikimr::NHullComp::TStrategyBalance<TKeyBarrier, TMemRecBarrier>;
            using TStrategyPromoteSsts = ::NKikimr::NHullComp::TStrategyPromoteSsts<TKeyBarrier, TMemRecBarrier>;

            EAction action = ActNothing;

            // try to promote ssts on higher levels w/o merging
            action = TStrategyPromoteSsts(HullCtx, Params.Boundaries, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // compact explicitly defined SST's, if set
            action = TStrategyExplicit(HullCtx, Params, LevelSnap, Task, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            // try to find what to compact based on levels balance
            action = TStrategyBalance(HullCtx, Params, LevelSnap, Task, Ranks, Yield).Select();
            if (action != ActNothing) {
                return action;
            }

            return action;
        }

    } // NHullComp
} // NKikimr
