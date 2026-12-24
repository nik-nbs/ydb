#pragma once

#include "phantom_flag_thresholds.h"

#include <ydb/library/actors/core/actor_bootstrapped.h>
#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all_snap.h>

namespace NKikimr::NSyncLog {

// Asks the skeleton for the thresholds of the blobs kept in the hull. The skeleton knows the SST index form, the SyncLog does not.
struct TEvCollectPhantomFlagThresholds
    : public TEventLocal<TEvCollectPhantomFlagThresholds, TEvBlobStorage::EvCollectPhantomFlagThresholds>
{};

struct TEvCollectPhantomFlagThresholdsResult
    : public TEventLocal<TEvCollectPhantomFlagThresholdsResult, TEvBlobStorage::EvCollectPhantomFlagThresholdsResult>
{
    TPhantomFlagThresholds Thresholds;

    explicit TEvCollectPhantomFlagThresholdsResult(TPhantomFlagThresholds&& thresholds)
        : Thresholds(std::move(thresholds))
    {}
};

template <class TSstIndex>
class TPhantomFlagThresholdsCollector : public TActorBootstrapped<TPhantomFlagThresholdsCollector<TSstIndex>> {
    THullDsSnap<TSstIndex> Snap;
    const TActorId Recipient;

public:
    static constexpr NKikimrServices::TActivity::EType ActorActivityType() {
        return NKikimrServices::TActivity::BS_PHANTOM_FLAG_STORAGE_BUILDER;
    }

    TPhantomFlagThresholdsCollector(THullDsSnap<TSstIndex>&& snap, const TActorId& recipient)
        : Snap(std::move(snap))
        , Recipient(recipient)
    {}

    void Bootstrap() {
        const auto& gtype = Snap.HullCtx->VCtx->Top->GType;
        TPhantomFlagThresholds thresholds(gtype);
        typename TLogoBlobsSnapshot<TSstIndex>::TIndexForwardIterator it(Snap.HullCtx, &Snap.LogoBlobsSnap);
        for (it.Seek(TLogoBlobID(0, 0, 0)); it.Valid(); it.Next()) {
            if (it.GetMemRec().GetIngress().IsKeep(gtype)) {
                thresholds.AddBlob(it.GetCurKey().LogoBlobID());
            }
        }
        this->Send(Recipient, NActors::NewEvent<TEvCollectPhantomFlagThresholdsResult>(std::move(thresholds)));
        this->PassAway();
    }
};

} // namespace NKikimr::NSyncLog
