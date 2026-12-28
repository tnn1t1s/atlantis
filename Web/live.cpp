// Live host for the browser's audio thread: three engines (bass, octave layer, drums) sharing one set of controls.
#include "Headless/InputStage.h"
#include "Plugin/Source/S950/Engine.h"
#include <memory>
#include <cstdlib>
using namespace s950;
#define X extern "C" __attribute__((used,visibility("default")))
namespace { std::unique_ptr<Engine> e[3]; std::shared_ptr<Sound> s12, s16, amen; double p[24]; float out[3][4096]; double drumUp = 0; }
enum { CUT, VELF, KEYF, A, D, S, R, FA, FD, FS, FR, FAMT, LEVEL, TUNE, VIB, WARP, FROM, TO, S1000 };
static std::shared_ptr<Sound> make (const float* x, int n, int bits, double root) { auto s = std::make_shared<Sound>(); headless::InputStageConfig c; c.enabled = true; c.targetSampleRate = 44100; c.bitDepth = bits; c.antiAliasFilter = false; int r = 44100; headless::processInputStage (x, n, 44100, c, s->audio, r); s->sourceRate = r; s->rootPitch = root; return s; }
X float* buf (int n) { return (float*) std::malloc (sizeof (float) * n); }
X float* outp (int i) { return out[i]; }
X void init (double sr) { for (auto& x : e) { x.reset (new Engine (sr)); x->dacMode.store (0); x->dacOversample.store (2); } }
X void sample (int which, float* x, int n, double up) { if (which == 0) { s12 = make (x, n, 12, 60); s16 = make (x, n, 16, 60); s12->loops = s16->loops = true; } else { amen = make (x, n, 12, 36); auto q = std::make_shared<Patch>(); KeygroupPatch k; k.keygroupIndex = 0; k.lowKey = k.highKey = 36; k.sound = amen; k.constantPitch = k.oneShot = true; k.zoneTranspose = up; q->keygroups.push_back (k); e[2]->setPatch (q); } }
X void setp (int i, double v) { p[i] = v; }
X void deep (int on) { cal::FloorHz = on ? 45.0 : 311.0; }
X void commit() {
  for (auto& s : { s12, s16 }) { s->loopFrom = (int) p[FROM]; s->loopTo = (int) p[TO]; }
  for (int i = 0; i < 2; ++i) { auto q = std::make_shared<Patch>(); KeygroupPatch k; k.keygroupIndex = 0; k.sound = p[S1000] ? s16 : s12;
    k.vcaAttack = p[A]; k.vcaDecay = p[D]; k.vcaSustain = p[S]; k.vcaRelease = p[R]; k.vcfAttack = p[FA]; k.vcfDecay = p[FD]; k.vcfSustain = p[FS]; k.vcfRelease = p[FR]; k.vcfAmount = p[FAMT];
    k.velToFilter = p[VELF]; k.keyToFilter = p[KEYF]; k.lfoDepth = p[VIB]; k.lfoRate = 50; k.warpDepth = p[WARP]; k.warpTime = 50; k.zoneFilter = p[CUT]; k.zoneLoudness = p[LEVEL]; k.zoneTranspose = p[TUNE] + (i ? 12 : 0);
    if (p[S1000]) { q->filterTopology = FilterTopology::Digital18dB; q->defaultPolyphony = 16; } q->keygroups.push_back (k); e[i]->collectRetiredPatch(); e[i]->setPatch (q); } }
X void on (int i, int n, int at) { e[i]->noteOn (n, 100, at); }
X void off (int i, int n, int at) { e[i]->noteOff (n, at); }
X void quiet() { for (auto& x : e) x->allNotesOff (0); }
X void render (int n) { for (int i = 0; i < 3; ++i) { e[i]->render (out[i], n); e[i]->collectRetiredPatch(); } }
