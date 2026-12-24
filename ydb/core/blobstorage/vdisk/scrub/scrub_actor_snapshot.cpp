#include "scrub_actor_impl.h"

namespace NKikimr {

    template <class TSstIndex>
    void TScrubCoroImpl<TSstIndex>::TakeSnapshot() {
        Send(ScrubCtx->SkeletonId, NActors::NewEvent<TEvTakeHullSnapshot>(false));
        CurrentState = TStringBuilder() << "waiting for Hull snapshot";
        auto res = WaitForSpecificEvent<TEvTakeHullSnapshotResult<TSstIndex>>(&TScrubCoroImpl::ProcessUnexpectedEvent);
        Snap.emplace(std::move(res->Get()->Snap));
        Snap->BlocksSnap.Destroy(); // blocks are not needed for operation
    }

    template <class TSstIndex>
    void TScrubCoroImpl<TSstIndex>::ReleaseSnapshot() {
        Snap.reset();
        BarriersEssence.Reset();
    }

    template <class TSstIndex>
    TIntrusivePtr<TBarriersSnapshot::TBarriersEssence> TScrubCoroImpl<TSstIndex>::GetBarriersEssence() {
        if (!BarriersEssence) {
            BarriersEssence = Snap->BarriersSnap.CreateEssence(Snap->HullCtx);
            Snap->BarriersSnap.Destroy();
        }
        return BarriersEssence;
    }

#define INSTANTIATE(TSstIndex) \
    template void TScrubCoroImpl<TSstIndex>::TakeSnapshot(); \
    template void TScrubCoroImpl<TSstIndex>::ReleaseSnapshot(); \
    template TIntrusivePtr<TBarriersSnapshot::TBarriersEssence> TScrubCoroImpl<TSstIndex>::GetBarriersEssence();
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

} // NKikimr
