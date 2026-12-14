#pragma once

#include "defs.h"
#include "blobstorage_synclogformat.h"
#include <ydb/core/base/blobstorage.h>
#include <ydb/core/blobstorage/base/blobstorage_syncstate.h>
#include <ydb/core/blobstorage/vdisk/common/vdisk_pdiskctx.h>
#include <ydb/core/blobstorage/vdisk/common/vdisk_lsnmngr.h>
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_it.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/hullbase_logoblob.h>

#include <functional>

namespace NKikimr {
    namespace NSyncLog {

        ////////////////////////////////////////////////////////////////////////////
        // TEvSyncLogPut -- put a record to synclog
        ////////////////////////////////////////////////////////////////////////////
        struct TEvSyncLogPut :
            public TEventLocal<TEvSyncLogPut, TEvBlobStorage::EvSyncLogPut>
        {
        public:
            TEvSyncLogPut(const TBlobStorageGroupType &gtype,
                          ui64 lsn,
                          const TLogoBlobID &id,
                          const TIngress &ingress) {
                SeqOfRecs.SetLogoBlob(gtype, lsn, id, ingress);
            }

            TEvSyncLogPut(ui64 lsn, ui64 tabletId, ui32 gen, ui64 issuerGuid) {
                SeqOfRecs.SetBlock(lsn, tabletId, gen, issuerGuid);
            }

            TEvSyncLogPut(const TBlobStorageGroupType &gtype,
                          ui64 lsn,
                          const NKikimrBlobStorage::TEvVCollectGarbage &record,
                          const TBarrierIngress &ingress) {
                SeqOfRecs.SetGC(gtype, lsn, 0, record, ingress);
            }

            TEvSyncLogPut(const TBlobStorageGroupType &gtype,
                          ui64 lsn,
                          const TDeque<TLogoBlobID>& phantoms) {
                SeqOfRecs.SetGC(gtype, lsn, phantoms);
            }

            const TSequenceOfRecs &GetRecs() const {
                return SeqOfRecs;
            }

            TString ToString() const {
                return SeqOfRecs.ToString();
            }

        private:
            TSequenceOfRecs SeqOfRecs;
        };

        ////////////////////////////////////////////////////////////////////////////
        // TEvSyncLogPutSst -- put a sst to synclog
        ////////////////////////////////////////////////////////////////////////////
        struct TEvSyncLogPutSst :
            public TEventLocal<TEvSyncLogPutSst, TEvBlobStorage::EvSyncLogPutSst>
        {
            using TRecordCallback = std::function<void(const TKeyLogoBlob&, const TMemRecLogoBlob&)>;

            // the SyncLog does not depend on the SST index form, so it gets the SST as its LSN range and records
            template <class TSstIndex>
            explicit TEvSyncLogPutSst(TIntrusivePtr<TLevelSegment<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>> levelSegment)
                : FirstLsn(levelSegment->Info.FirstLsn)
                , LastLsn(levelSegment->Info.LastLsn)
                , ForEachRecord([seg = std::move(levelSegment)](const TRecordCallback& callback) {
                    typename TLevelSegment<TKeyLogoBlob, TMemRecLogoBlob, TSstIndex>::TMemIterator it(seg.Get());
                    for (it.SeekToFirst(); it.Valid(); it.Next()) {
                        callback(it.GetCurKey(), it.GetMemRec());
                    }
                })
            {}

            const ui64 FirstLsn;
            const ui64 LastLsn;
            // calls the callback for every record of the SST in key order
            const std::function<void(const TRecordCallback&)> ForEachRecord;
        };

        ////////////////////////////////////////////////////////////////////////////
        // TEvSyncLogDbBirthLsn -- tell synclog about DbBirthLsn
        ////////////////////////////////////////////////////////////////////////////
        struct TEvSyncLogDbBirthLsn :
            public TEventLocal<TEvSyncLogDbBirthLsn, TEvBlobStorage::EvSyncLogDbBirthLsn>
        {
            ui64 DbBirthLsn = 0;

            TEvSyncLogDbBirthLsn(ui64 dbBirthLsn)
                : DbBirthLsn(dbBirthLsn)
            {}
        };

        ////////////////////////////////////////////////////////////////////////////
        // Reserve the incremental tail following a full-sync snapshot.
        ////////////////////////////////////////////////////////////////////////////
        struct TEvSyncLogReserveFullSync
            : TEventLocal<TEvSyncLogReserveFullSync, TEvBlobStorage::EvSyncLogReserveFullSync>
        {
            const ui32 OrderNumber;
            const ui64 Lsn;

            TEvSyncLogReserveFullSync(ui32 orderNumber, ui64 lsn)
                : OrderNumber(orderNumber)
                , Lsn(lsn)
            {}
        };

        struct TEvSyncLogReserveFullSyncResult
            : TEventLocal<TEvSyncLogReserveFullSyncResult, TEvBlobStorage::EvSyncLogReserveFullSyncResult>
        {
            const bool Reserved;

            explicit TEvSyncLogReserveFullSyncResult(bool reserved)
                : Reserved(reserved)
            {}
        };

        struct TEvSyncLogWatch : TEventLocal<TEvSyncLogWatch, TEvBlobStorage::EvSyncLogWatch> {
            const ui64 AfterLsn;
            const bool Subscribe;

            TEvSyncLogWatch(ui64 afterLsn, bool subscribe)
                : AfterLsn(afterLsn)
                , Subscribe(subscribe)
            {}
        };

        struct TEvSyncLogChanged : TEventLocal<TEvSyncLogChanged, TEvBlobStorage::EvSyncLogChanged> {};

        ////////////////////////////////////////////////////////////////////////////
        // TEvSyncLogRead -- read from synclog (sync)
        ////////////////////////////////////////////////////////////////////////////
        struct TEvSyncLogRead :
            public TEventLocal<TEvSyncLogRead, TEvBlobStorage::EvSyncLogRead>
        {
            TSyncState SyncState;
            TVDiskID SourceVDiskID;
            TVDiskID TargetVDiskID;
            TActorId Recipient;
            const TInstant Now;
            ui32 Channel;

            TEvSyncLogRead(const TSyncState &syncState,
                           const TVDiskID &sourceVDisk,
                           const TVDiskID &targetVDisk,
                           const TActorId &recipient,
                           const TInstant &now,
                           ui32 channel)
                : SyncState(syncState)
                , SourceVDiskID(sourceVDisk)
                , TargetVDiskID(targetVDisk)
                , Recipient(recipient)
                , Now(now)
                , Channel(channel)
            {}
        };
    } // NSyncLog
} // NKikimr
