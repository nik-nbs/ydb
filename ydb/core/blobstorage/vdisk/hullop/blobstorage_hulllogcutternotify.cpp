#include "blobstorage_hulllogcutternotify.h"
#include <ydb/core/blobstorage/vdisk/common/blobstorage_dblogcutter.h>
#include <ydb/core/blobstorage/vdisk/hulldb/generic/hullds_sst_index_forms.h>

#define YDB_LOG_THIS_FILE_COMPONENT NKikimrServices::BS_LOGCUTTER

namespace NKikimr {

    ////////////////////////////////////////////////////////////////////////////
    // THullLogCutterNotifier
    ////////////////////////////////////////////////////////////////////////////
    // must be run on the same mailbox with TSkeleton
    template <class TSstIndex>
    class THullLogCutterNotifier : public TActor<THullLogCutterNotifier<TSstIndex>> {
        using TThis = THullLogCutterNotifier;
        using TBase = TActor<THullLogCutterNotifier<TSstIndex>>;
        using TBase::Die;
        const TVDiskContextPtr VCtx;
        const TActorId LogCutterId;
        const TIntrusivePtr<THullDs<TSstIndex>> HullDs;
        TMaybe<ui64> PreviousCutLsn;

        TString PreviousCutLsnToString() const {
            TStringStream s;
            s << PreviousCutLsn;
            return s.Str();
        }

        void Handle(TEvents::TEvCompleted::TPtr &ev, const TActorContext &ctx) {
            Y_UNUSED(ev);

            const ui64 lsn = HullDs->GetFirstLsnToKeep();
            YDB_LOG_DEBUG_CTX(ctx, VDISKP(VCtx->VDiskLogPrefix, "THullLogCutterNotifier: lsn# %" PRIu64 " PreviousCutLsn# %s", lsn, PreviousCutLsnToString().data()));

            if (lsn != ui64(-1)) {
                Y_VERIFY_S(!PreviousCutLsn || *PreviousCutLsn <= lsn, VCtx->VDiskLogPrefix);
                if (!PreviousCutLsn || PreviousCutLsn < lsn) {
                    ctx.Send(LogCutterId, NActors::NewEvent<TEvVDiskCutLog>(TEvVDiskCutLog::Hull, lsn));
                    PreviousCutLsn = lsn;
                }
            }
        }

        void HandlePoison(TEvents::TEvPoisonPill::TPtr &ev, const TActorContext &ctx) {
            Y_UNUSED(ev);
            Die(ctx);
        }

        STRICT_STFUNC(StateFunc,
            HFunc(TEvents::TEvCompleted, Handle);
            HFunc(TEvents::TEvPoisonPill, HandlePoison)
        )

    public:
        static constexpr NKikimrServices::TActivity::EType ActorActivityType() {
            return NKikimrServices::TActivity::BS_HULL_LOG_CUTTER_NOTIFY;
        }

        THullLogCutterNotifier(
                const TVDiskContextPtr &vctx,
                const TActorId &logCutterId,
                TIntrusivePtr<THullDs<TSstIndex>> hullDs)
            : TBase(&TThis::StateFunc)
            , VCtx(vctx)
            , LogCutterId(logCutterId)
            , HullDs(std::move(hullDs))
        {}
    };


    ////////////////////////////////////////////////////////////////////////////
    // CreateHullLogCutterNotifier
    ////////////////////////////////////////////////////////////////////////////
    template <class TSstIndex>
    IActor* CreateHullLogCutterNotifier(
            const TVDiskContextPtr &vctx,
            const TActorId &logCutterId,
            TIntrusivePtr<THullDs<TSstIndex>> hullDs) {
        Y_VERIFY_S(logCutterId, vctx->VDiskLogPrefix);
        return new THullLogCutterNotifier<TSstIndex>(vctx, logCutterId, std::move(hullDs));
    }

#define INSTANTIATE(TSstIndex) \
    template IActor* CreateHullLogCutterNotifier<TSstIndex>(const TVDiskContextPtr&, const TActorId&, \
        TIntrusivePtr<THullDs<TSstIndex>>);
    VDISK_FOR_EACH_LOGOBLOB_SST_INDEX_FORM(INSTANTIATE)
#undef INSTANTIATE

} // NKikimr
