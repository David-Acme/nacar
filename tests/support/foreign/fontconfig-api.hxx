#pragma once

#include <cstdint>

using FcChar8 = unsigned char;
using FcChar32 = unsigned int;
using FcBool = int;

enum FcResult
{
  FcResultMatch,
  FcResultNoMatch,
  FcResultTypeMismatch,
  FcResultNoId,
  FcResultOutOfMemory
};

enum FcMatchKind
{
  FcMatchPattern,
  FcMatchFont,
  FcMatchScan,
  FcMatchKindEnd,
  FcMatchKindBegin = FcMatchPattern
};

struct FcCharSet;
struct FcConfig;
struct FcFontSet;
struct FcPattern;

extern "C" {
void FcFini(void);
FcConfig* FcConfigGetCurrent(void);
FcConfig* FcInitLoadConfigAndFonts(void);
void FcConfigDestroy(FcConfig* config);
FcBool FcConfigSubstitute(FcConfig* config, FcPattern* p, FcMatchKind kind);
void FcDefaultSubstitute(FcPattern* pattern);
FcBool FcInit(void);
FcConfig* FcInitLoadConfig(void);
FcBool FcInitReinitialize(void);
FcBool FcInitBringUptoDate(void);
void FcConfigSetDefaultSubstitute(FcConfig* config, FcPattern* pattern);
FcPattern* FcPatternCreate(void);
void FcPatternDestroy(FcPattern* p);
FcBool FcPatternAddString(FcPattern* p, const char* object, const FcChar8* s);
FcBool FcPatternAddInteger(FcPattern* p, const char* object, int i);
FcBool FcPatternAddCharSet(FcPattern* p, const char* object,
                           const FcCharSet* c);
FcResult FcPatternGetInteger(const FcPattern* p, const char* object, int n,
                             int* i);
FcResult FcPatternGetString(const FcPattern* p, const char* object, int n,
                            FcChar8** s);
FcResult FcPatternGetCharSet(const FcPattern* p, const char* object, int n,
                             FcCharSet** c);
FcCharSet* FcCharSetCreate(void);
void FcCharSetDestroy(FcCharSet* fcs);
FcBool FcCharSetAddChar(FcCharSet* fcs, FcChar32 ucs4);
FcBool FcCharSetHasChar(const FcCharSet* fcs, FcChar32 ucs4);
FcPattern* FcFontMatch(FcConfig* config, FcPattern* p, FcResult* result);
FcFontSet* FcFontSort(FcConfig* config, FcPattern* p, FcBool trim,
                      FcCharSet** csp, FcResult* result);
void FcFontSetDestroy(FcFontSet* s);
int FcWeightFromOpenType(int ot_weight);
}
