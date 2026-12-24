#pragma once

#include "defs.h"
#include "syncer_context.h"
#include "blobstorage_syncer_data.h"
#include <ydb/core/blobstorage/vdisk/hulldb/base/blobstorage_hulldefs.h>
#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all.h>
#include <ydb/core/blobstorage/pdisk/blobstorage_pdisk.h>

namespace NKikimr::NSyncer {

// The syncer scheduler asks the skeleton to start the index merger, because the merger adds SSTs to the hull database, which
// the syncer does not have. The merger answers the scheduler with TEvSyncerFullSyncFinished, which carries the same MergeId.
struct TEvStartIndexMerger
    : public TEventLocal<TEvStartIndexMerger, TEvBlobStorage::EvStartIndexMerger>
{
    const ui64 MergeId;
    const TSyncerContextPtr SyncerCtx;
    const std::unordered_map<TVDiskID, TPeerSyncState> SyncStates;
    const TIntrusivePtr<TBlobStorageGroupInfo> GInfo;

    TEvStartIndexMerger(ui64 mergeId, TSyncerContextPtr syncerCtx, std::unordered_map<TVDiskID, TPeerSyncState> syncStates,
            TIntrusivePtr<TBlobStorageGroupInfo> info)
        : MergeId(mergeId)
        , SyncerCtx(std::move(syncerCtx))
        , SyncStates(std::move(syncStates))
        , GInfo(std::move(info))
    {}
};

// The merger tells the skeleton with TEvGone when it is done.
template <class TSstIndex>
IActor* CreateIndexMergerActor(
    const TActorId& schedulerActorId,
    const TEvStartIndexMerger& request,
    const THullDs<TSstIndex>& hullDs);

} // namespace NKikimr::NSyncer
