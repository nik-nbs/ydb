#pragma once

#include "defs.h"

#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all_snap.h>
#include <ydb/core/blobstorage/vdisk/common/vdisk_response.h>

namespace NKikimr {

    // TSstIndex is the LogoBlob SST index form of the VDisk: the actor takes snapshots of it between quanta,
    // so it is given explicitly for Blocks and Barriers
    template <class TSstIndex>
    IActor* CreateLevelIndexStatActor(
        const TIntrusivePtr<THullCtx>& hullCtx,
        const TActorId& parentId,
        TLogoBlobsSnapshot<TSstIndex>&& snapshot,
        TEvBlobStorage::TEvVDbStat::TPtr& ev,
        std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result);

    template <class TSstIndex>
    IActor* CreateLevelIndexStatActor(
        const TIntrusivePtr<THullCtx>& hullCtx,
        const TActorId& parentId,
        TBlocksSnapshot&& snapshot,
        TEvBlobStorage::TEvVDbStat::TPtr& ev,
        std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result);

    template <class TSstIndex>
    IActor* CreateLevelIndexStatActor(
        const TIntrusivePtr<THullCtx>& hullCtx,
        const TActorId& parentId,
        TLevelIndexSnapshot<TKeyBarrier, TMemRecBarrier>&& snapshot,
        TEvBlobStorage::TEvVDbStat::TPtr& ev,
        std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result);

    template <class TSstIndex>
    IActor* CreateLevelIndexStatActor(
        const TIntrusivePtr<THullCtx>& hullCtx,
        const TActorId& parentId,
        TLogoBlobsSnapshot<TSstIndex>&& snapshot,
        TEvGetLogoBlobIndexStatRequest::TPtr& ev,
        std::unique_ptr<TEvGetLogoBlobIndexStatResponse> result);

} // NKikimr
