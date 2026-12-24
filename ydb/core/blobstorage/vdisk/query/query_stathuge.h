#pragma once

#include "defs.h"
#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all_snap.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // CreateHugeStatActor
    // Report huge blobs usage statistics based on database traversal
    ////////////////////////////////////////////////////////////////////////////
    class THugeBlobCtx;
    template <class TSstIndex>
    IActor *CreateHugeStatActor(
            TIntrusivePtr<THullCtx> hullCtx,
            const std::shared_ptr<THugeBlobCtx> &hugeBlobCtx,
            const TActorId &parentId,
            TLogoBlobsSnapshot<TSstIndex> &&logoBlobsSnap,
            TEvBlobStorage::TEvVDbStat::TPtr &ev,
            std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result);

} // NKikimr

