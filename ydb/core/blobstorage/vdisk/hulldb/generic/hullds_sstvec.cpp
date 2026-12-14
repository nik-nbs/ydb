#include "hullds_sstvec_it.h"

namespace NKikimr {

    template struct TOrderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TTwoLevelLogoBlobSstIndex>;
    template struct TOrderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template struct TOrderedLevelSegments<TKeyBarrier, TMemRecBarrier>;
    template struct TOrderedLevelSegments<TKeyBlock, TMemRecBlock>;

    template struct TUnorderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TTwoLevelLogoBlobSstIndex>;
    template struct TUnorderedLevelSegments<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template struct TUnorderedLevelSegments<TKeyBarrier, TMemRecBarrier>;
    template struct TUnorderedLevelSegments<TKeyBlock, TMemRecBlock>;

} // NKikimr
