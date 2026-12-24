#pragma once

#include "defs.h"

#include <ydb/core/blobstorage/vdisk/hulldb/hull_ds_all.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // CreateHullLogCutterNotifier
    // It periodically notifies LogCutter about Hull first lsn to keep
    ////////////////////////////////////////////////////////////////////////////
    class TVDiskContext;
    using TVDiskContextPtr = TIntrusivePtr<TVDiskContext>;

    template <class TSstIndex>
    IActor* CreateHullLogCutterNotifier(
            const TVDiskContextPtr &vctx,
            const TActorId &logCutterId,
            TIntrusivePtr<THullDs<TSstIndex>> hullDs);

} // NKikimr
