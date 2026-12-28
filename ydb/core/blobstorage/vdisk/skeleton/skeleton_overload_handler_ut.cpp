#include "skeleton_overload_handler.h"

#include <ydb/core/blobstorage/vdisk/hulldb/base/hullds_ut.h>
#include <ydb/core/testlib/basics/appdata.h>
#include <ydb/core/testlib/basics/runtime.h>

#include <library/cpp/testing/unittest/registar.h>

namespace NKikimr {
namespace {

    class TRunner : public TActorBootstrapped<TRunner> {
        const TActorId Edge;
        const std::function<void(const TActorContext&)> Func;

    public:
        TRunner(const TActorId& edge, std::function<void(const TActorContext&)> func)
            : Edge(edge)
            , Func(std::move(func))
        {}

        void Bootstrap(const TActorContext& ctx) {
            Func(ctx);
            ctx.Send(Edge, NActors::NewEvent<TEvents::TEvWakeup>());
            PassAway();
        }
    };

    struct TSetup {
        static constexpr ui64 WriteSpeed = 1'000'000;

        TTestBasicRuntime Runtime;
        TTestContexts Contexts;
        TIntrusivePtr<TVDiskConfig> VCfg = MakeIntrusive<TVDiskConfig>(TVDiskConfig::TBaseInfo::SampleForTests());
        TActorId Edge;
        std::unique_ptr<TOverloadHandler> Handler;
        ui32 Processed = 0;

        TSetup() {
            TAppPrepare app;
            app.FeatureFlags.SetEnableVDiskThrottling(true);
            Runtime.Initialize(app.Unwrap());
            Edge = Runtime.AllocateEdgeActor();

            VCfg->ThrottlingMinLevel0SstCount = TControlWrapper(10);
            VCfg->ThrottlingMaxLevel0SstCount = TControlWrapper(30);
            VCfg->ThrottlingMinInplacedSizeSSD = TControlWrapper(100);
            VCfg->ThrottlingMaxInplacedSizeSSD = TControlWrapper(300);
            VCfg->ThrottlingMinOccupancyPerMille = TControlWrapper(1000);
            VCfg->ThrottlingMaxOccupancyPerMille = TControlWrapper(1000);

            auto dsk = MakeIntrusive<TPDiskParams>(ui8(1), 1u, 0u, 128u << 20, 4096u, 0u, WriteSpeed, WriteSpeed, 65536u, 65536u,
                65536u, NPDisk::DEVICE_TYPE_SSD, false, 4096u);
            auto vctx = Contexts.GetVCtx();
            Handler = std::make_unique<TOverloadHandler>(VCfg, vctx, std::make_shared<TPDiskCtx>(dsk, Edge, TString()),
                NMonGroup::TSkeletonOverloadGroup(vctx->VDiskCounters, "subsystem", "emergency"),
                [](const TActorContext&, TEvBlobStorage::TEvVMovedPatch::TPtr) {},
                [](const TActorContext&, TEvBlobStorage::TEvVPatchStart::TPtr) {},
                [this](const TActorContext&, TEvBlobStorage::TEvVPut::TPtr) { ++Processed; },
                [](const TActorContext&, TEvBlobStorage::TEvVMultiPut::TPtr) {});
        }

        void Run(std::function<void(const TActorContext&)> func) {
            Runtime.Register(new TRunner(Edge, std::move(func)));
            Runtime.GrabEdgeEventRethrow<TEvents::TEvWakeup>(Edge);
        }

        bool Postpone() {
            auto put = std::make_unique<TEvBlobStorage::TEvVPut>();
            put->StorePayload(TRope(TString(1000, 'x')), false);
            TEvBlobStorage::TEvVPut::TPtr ev(static_cast<TEventHandle<TEvBlobStorage::TEvVPut>*>(
                new IEventHandle(Edge, Edge, put.release())));
            bool postponed = false;
            Run([&](const TActorContext&) { postponed = Handler->PostponeEvent(ev); });
            return postponed;
        }

        void Actualize(const THullSatisfactionRanks& ranks) {
            Run([&](const TActorContext& ctx) { Handler->ActualizeWeights(ctx, ranks); });
        }

        void Process(const THullSatisfactionRanks& ranks, ui64 level0SstCount = 0, ui64 inplacedDataSize = 0) {
            Run([&](const TActorContext& ctx) {
                Handler->ProcessPostponedEvents(ctx, 16, ranks, level0SstCount, inplacedDataSize);
            });
        }
    };

    THullSatisfactionRanks FreshRank(EHullDbType type, ui64 rank) {
        THullSatisfactionRanks ranks;
        ranks.Fresh[ui32(type)] = TSatisfactionRank::MkRatio(rank, 1);
        return ranks;
    }

} // namespace

    Y_UNIT_TEST_SUITE(TOverloadHandler) {
        Y_UNIT_TEST(StopsPutsWhileFreshRankIsHigh) {
            TSetup setup;
            UNIT_ASSERT(!setup.Postpone());

            setup.Actualize(FreshRank(EHullDbType::Blocks, 3));
            UNIT_ASSERT(setup.Postpone());

            // Blocks have no rank here, so they keep the high one
            setup.Process(FreshRank(EHullDbType::LogoBlobs, 0));
            UNIT_ASSERT_VALUES_EQUAL(setup.Processed, 0);

            // the level rank does not stop puts
            auto ranks = FreshRank(EHullDbType::Blocks, 0);
            ranks.Level[ui32(EHullDbType::LogoBlobs)] = TSatisfactionRank::MkRatio(5, 1);
            setup.Process(ranks);
            UNIT_ASSERT_VALUES_EQUAL(setup.Processed, 1);
            UNIT_ASSERT(!setup.Postpone());
            UNIT_ASSERT_VALUES_EQUAL(setup.Handler->GetIntegralRankPercent(), 500);
        }

        Y_UNIT_TEST(ThrottlesByLevel0SstCount) {
            TSetup setup;
            setup.Process({}, 20);
            UNIT_ASSERT(setup.Handler->IsThrottling());
            UNIT_ASSERT_VALUES_EQUAL(setup.Handler->GetThrottlingRate(), 500); // halfway between 10 and 30
            UNIT_ASSERT(setup.Postpone());

            setup.Process({}, 20);
            UNIT_ASSERT_VALUES_EQUAL(setup.Processed, 0); // no bytes available yet
            setup.Runtime.AdvanceCurrentTime(TDuration::MilliSeconds(10));
            setup.Process({}, 20);
            UNIT_ASSERT_VALUES_EQUAL(setup.Processed, 1);

            setup.Process({}, 10);
            UNIT_ASSERT(!setup.Handler->IsThrottling());
            UNIT_ASSERT(!setup.Postpone());
        }

        Y_UNIT_TEST(ThrottlesByInplacedDataSize) {
            TSetup setup;
            setup.Process({}, 0, 100);
            UNIT_ASSERT(!setup.Handler->IsThrottling());
            setup.Process({}, 0, 250);
            UNIT_ASSERT(setup.Handler->IsThrottling());
            UNIT_ASSERT_VALUES_EQUAL(setup.Handler->GetThrottlingRate(), 250);
        }
    }

} // namespace NKikimr
