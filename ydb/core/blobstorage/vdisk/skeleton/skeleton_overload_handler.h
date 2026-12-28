#pragma once
#include "defs.h"
#include <ydb/core/base/blobstorage.h>
#include <ydb/core/blobstorage/vdisk/common/vdisk_pdiskctx.h>
#include <ydb/core/blobstorage/vdisk/hulldb/base/blobstorage_hullsatisfactionrank.h>
#include <ydb/core/blobstorage/vdisk/syncer/blobstorage_syncer_localwriter.h>
#include <ydb/core/blobstorage/vdisk/anubis_osiris/blobstorage_anubis_osiris.h>
#include <ydb/core/control/lib/immediate_control_board_impl.h>

#include <array>
#include <optional>

namespace NKikimr {

    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // TEvKickEmergencyPutQueue
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    class TEvKickEmergencyPutQueue : public TEventLocal<
        TEvKickEmergencyPutQueue,
        TEvBlobStorage::EvKickEmergencyPutQueue>
    {};

    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // TEvWakeupEmergencyPutQueue
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    class TEvWakeupEmergencyPutQueue : public TEventLocal<
                    TEvWakeupEmergencyPutQueue,
                    TEvBlobStorage::EvWakeupEmergencyPutQueue>
    {};


    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // TEmergencyQueue -- forward declaration for a queue that is used to implement TOverloadHandler.
    // and other declarations
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    class TEmergencyQueue;
    class TPDiskCtx;
    class TThrottlingController;

    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // Handlers for postponed events
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    using TVMovedPatchHandler = std::function<void(const TActorContext &ctx,
            TEvBlobStorage::TEvVMovedPatch::TPtr ev)>;
    using TVPatchStartHandler = std::function<void(const TActorContext &ctx,
            TEvBlobStorage::TEvVPatchStart::TPtr ev)>;
    using TVPutHandler = std::function<void(const TActorContext &ctx,
            TEvBlobStorage::TEvVPut::TPtr ev)>;
    using TVMultiPutHandler = std::function<void(const TActorContext &ctx,
            TEvBlobStorage::TEvVMultiPut::TPtr ev)>;

    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // THullSatisfactionRanks -- ranks of the Hull databases that TOverloadHandler has to update.
    // A database without a rank here keeps the one it has.
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    struct THullSatisfactionRanks {
        using TRanks = std::array<std::optional<TSatisfactionRank>, ui32(EHullDbType::Max)>;
        TRanks Fresh;
        TRanks Level;
    };

    ///////////////////////////////////////////////////////////////////////////////////////////////////
    // TOverloadHandler is used to postpone or throttle events if message put rate is too high.
    // Message put rate can be very high, so that we don't have enough time to compact Hull database.
    // We provide two mechanisms to handle this problem:
    // 1. Dynamic PDisk Scheduler weights -- compaction weights are changed by the system based on
    //    compaction satisfaction rank
    // 2. Emergency queue -- we stop processing put messages until compaction if satisfaction rank
    //    becomes acceptable
    ///////////////////////////////////////////////////////////////////////////////////////////////////
    class TOverloadHandler {
    public:
        TOverloadHandler(
                const TIntrusivePtr<TVDiskConfig> &vcfg,
                const TIntrusivePtr<TVDiskContext> &vctx,
                const TPDiskCtxPtr &pdiskCtx,
                NMonGroup::TSkeletonOverloadGroup &&mon,
                TVMovedPatchHandler &&vMovedPatch,
                TVPatchStartHandler &&vPatchStart,
                TVPutHandler &&vput,
                TVMultiPutHandler &&vMultiPut);
        ~TOverloadHandler();

        // call it when Hull database is changed (puts, etc) -- it updates ranks
        void ActualizeWeights(const TActorContext &ctx, const THullSatisfactionRanks &ranks);
        // call it when Hull database is changed after compaction -- it updates ranks and starts
        // processing of postponed events; it returns true when we need to continue event processing
        // also it is called periodically and scheduled according to current throttling speed
        // level0SstCount and inplacedDataSize describe the LogoBlobs database
        bool ProcessPostponedEvents(const TActorContext &ctx, int batchSize, const THullSatisfactionRanks &ranks,
            ui64 level0SstCount, ui64 inplacedDataSize);

        // Postpone event in case of overload
        template<typename TEv>
        bool PostponeEvent(TAutoPtr<TEventHandle<TEv>> &ev);

        static void ToWhiteboard(const TOverloadHandler *this_, NKikimrWhiteboard::TVDiskSatisfactionRank &v);
        ui32 GetIntegralRankPercent() const;
        void Feedback(const NPDisk::TEvConfigureSchedulerResult &res, const TActorContext &ctx);
        void RenderHtml(IOutputStream &str);

        void OnKickEmergencyPutQueue();

        void SetLogChunkCount(ui32 logChunkCount);
        bool IsThrottling() const;
        ui32 GetThrottlingRate() const; // permille

    private:
        TIntrusivePtr<TVDiskContext> VCtx;
        NMonGroup::TSkeletonOverloadGroup Mon;
        std::unique_ptr<TEmergencyQueue> EmergencyQueue;
        std::shared_ptr<TDynamicPDiskWeightsManager> DynamicPDiskWeightsManager;
        std::unique_ptr<TThrottlingController> ThrottlingController;
        bool KickInFlight = false;
        ui32 LogChunkCount = 0;
    };

} // NKikimr
