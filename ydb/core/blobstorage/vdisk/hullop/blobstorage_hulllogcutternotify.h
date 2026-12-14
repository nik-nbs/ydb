#pragma once

#include "defs.h"

#include <functional>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // CreateHullLogCutterNotifier
    // It periodically notifies LogCutter about Hull first lsn to keep
    ////////////////////////////////////////////////////////////////////////////
    class TVDiskContext;
    using TVDiskContextPtr = TIntrusivePtr<TVDiskContext>;

    // getFirstLsnToKeep is called on the notifier's (that is, the skeleton's) mailbox
    IActor* CreateHullLogCutterNotifier(
            const TVDiskContextPtr &vctx,
            const TActorId &logCutterId,
            std::function<ui64()> getFirstLsnToKeep);

} // NKikimr
