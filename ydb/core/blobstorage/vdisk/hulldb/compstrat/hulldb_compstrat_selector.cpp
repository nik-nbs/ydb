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
        // The strategy chain: the full one for LogoBlobs, a short one for Blocks and Barriers
        ///////////////////////////////////////////////////////////////////////////////////////
        template <class TKey, class TMemRec, class TSstIndex>
        EAction TStrategy<TKey, TMemRec, TSstIndex>::SelectAction() {
            if constexpr (std::is_same_v<TKey, TKeyLogoBlob>) {
                EAction action = ActNothing;

                using TStrategyExplicit = NHullComp::TStrategyExplicit<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyBalance = NHullComp::TStrategyBalance<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyDelSst = NHullComp::TStrategyDelSst<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyFreeSpace = NHullComp::TStrategyFreeSpace<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyPromoteSsts = NHullComp::TStrategyPromoteSsts<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyStorageRatio = NHullComp::TStrategyStorageRatio<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategySqueeze = NHullComp::TStrategySqueeze<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
                using TStrategyEmergency = NHullComp::TStrategyEmergency<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;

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
        
            } else {
                using TStrategyBalance = ::NKikimr::NHullComp::TStrategyBalance<TKey, TMemRec, TSstIndex>;
                using TStrategyPromoteSsts = ::NKikimr::NHullComp::TStrategyPromoteSsts<TKey, TMemRec, TSstIndex>;
                using TStrategyExplicit = ::NKikimr::NHullComp::TStrategyExplicit<TKey, TMemRec, TSstIndex>;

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
        }

#define INSTANTIATE(TSstIndex) template class TStrategy<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>;
        VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE
        template class TStrategy<TKeyBlock, TMemRecBlock>;
        template class TStrategy<TKeyBarrier, TMemRecBarrier>;

    } // NHullComp
} // NKikimr
