#pragma once

#include "defs.h"
#include <ydb/core/blobstorage/vdisk/common/vdisk_events.h>

namespace NKikimr {

    template <class TSstIndex>
    struct THullDs;

    ////////////////////////////////////////////////////////////////////////////
    // CreateTabletStatActor
    // Report all this VDisk knows about the requested Tablet
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    IActor *CreateTabletStatActor(const THullDs<TSstIndex> &hullDs,
                                  const TActorId &parentId,
                                  TEvBlobStorage::TEvVDbStat::TPtr &ev,
                                  std::unique_ptr<TEvBlobStorage::TEvVDbStatResult> result);
} // NKikimr

