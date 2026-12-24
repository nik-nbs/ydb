#pragma once

#include "defs.h"

#include <ydb/core/base/blobstorage.h>
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_idx.h>

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // TEvStartupDataSyncDone
    ////////////////////////////////////////////////////////////////////////////
    struct TEvStartupDataSyncDone
        : public TEventLocal<TEvStartupDataSyncDone, TEvBlobStorage::EvStartupDataSyncDone>
    {};

    ////////////////////////////////////////////////////////////////////////////
    // SYNCER ACTOR CREATOR
    ////////////////////////////////////////////////////////////////////////////
    class TSyncerContext;
    class TBlobStorageGroupInfo;
    struct TSyncerData;
    template <class TSstIndex>
    IActor* CreateSyncerSchedulerActor(const TIntrusivePtr<TSyncerContext> &sc,
                                       const TIntrusivePtr<TBlobStorageGroupInfo> &info,
                                       const TIntrusivePtr<TSyncerData> &syncerData,
                                       const TActorId &committerId,
                                       const TActorId &notifyId,
                                       THashMap<ui32, TActorId> recoveredPeers,
                                       TIntrusivePtr<TLevelIndex<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>> levelIndexLogoBlob);

} // NKikimr
