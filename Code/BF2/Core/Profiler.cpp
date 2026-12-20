// Profiler implementation for the shipped image, whose disabled instrumentation methods are no-ops.
// Source path [INFERRED]. Preserve constructor initialization order, the destructor's retained
// timer/formatter allocations and createNewTimerId's unchecked 512-entry table access.

#include "Profiler.h"

#include "Ids.h"            // IID_IBase, IID_IProfilerClient
#include "StringUtil.h"     // compareIgnoreCase(const char*, const char*)   0x83D0510
#include "System.h"         // g_system (ds:0x8AC0D20), System::resetExactTime  0x83D2080
#include "SystemInfo.h"
#include "ReportFormatter.h"
#include "EventManager.h"
#include "../IO/File/FileManager.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#if defined(_WIN32)
#include <windows.h>
#endif

namespace dice {
namespace hfe {

namespace {
#if defined(_WIN32)
// [INFERRED] Name. PE ds:0x96EF58, initially zero; the global timer owns this gate.
unsigned int profilerControlThread = 0;
#endif
inline unsigned long long profilerTicks()
{
#if defined(_MSC_VER)
    return __rdtsc();
#elif defined(__i386__) || defined(__x86_64__)
    unsigned int low, high;
    __asm__ __volatile__("rdtsc" : "=a"(low), "=d"(high));
    return (static_cast<unsigned long long>(high) << 32) | low;
#elif defined(__aarch64__)
    // [CHOSEN, not recovered] Use the native counter paired with System's arm64 calibration.
    unsigned long long ticks;
    __asm__ __volatile__("mrs %0, cntvct_el0" : "=r"(ticks));
    return ticks;
#else
    // [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: profiler-platform-counter]
    // Supply the platform counter used by System and validate the calibration before removal.
    std::fprintf(stderr, "[FRONTIER] dice::hfe::Profiler::doCalibration platform counter\n");
    std::fflush(stderr);
    std::abort();
#endif
}

// [INFERRED] Helper name. The report instructions load these adjacent words as unsigned qwords.
inline unsigned long long profilerValue(unsigned int low, unsigned int high)
{
    return (static_cast<unsigned long long>(high) << 32) | low;
}
} // namespace

// Borrowed name used for the root profiling timer.
const char* globalTimerName = "GlobalTimer";        // string data at 0x88D12C1

// Creates a disabled, one-reference profiler and returns the requested interface.
// Rejects aggregation; an IID mismatch releases and destroys the new object.
IBase* Profiler::create(unsigned int iid, IBase* outer)
{
    if (outer)
        return 0;

    Profiler* self = new Profiler(false);

    IBase* result = static_cast<IBase*>(self->queryInterface(iid));
    if (!result)
        self->release();

    return result;
}

// Creates timers and profiling state. m_field1120 intentionally reads m_enable before it is initialized.
Profiler::Profiler(bool enable)
    : m_refCount(1)                     // +0x0008  0x83C6451: mov dword ptr [edi+8], 1
                                        // m_timerInfo[512] default-constructs here - the
                                        //   `add ebx, 8` loop at 0x83C6460, 512 iterations.
    , m_currentThread(0)                // +0x1110
    , m_field1114(0)                    // +0x1114
    , m_field1118(0)                    // +0x1118
    , m_field111C(0)                    // +0x111C
    , m_field1120(m_enable)             // +0x1120  0x83C6471/0x83C648C  defect 1, see above
    , m_field1124(0)                    // +0x1124
    , m_field1128(0)                    // +0x1128
    , m_calibrationResult(0)            // +0x112C  0x83C64A4 / 0x83C64AC - the 64-bit pair
    , m_calibrationIterations(10)       // +0x1134  0x83C64C7 (= 10) / 0x83C64D5 (high half = 0)
    , m_enableVTune(false)              // +0x113C
    , m_numTimers(0)                    // +0x1140
    , m_field1144(0)                    // +0x1144
    , m_field1148(0)                    // +0x1148
    , m_enablePageFaults(false)         // +0x114C
    , m_field114D(false)                // +0x114D
                                        // m_field1150 and m_hole1158 retain their original uninitialized state.
    , m_reportFormatter(0)              // +0x11A4
    , m_xmlFormatter(new XmlReportFormatter())       // ELF 0x083C656E..0x083C66F2
    , m_plainFormatter(new PlainReportFormatter())   // ELF 0x083C66F8..0x083C67F5
{
    m_rootTimer = new Timer();                          // 0x83C6805 operator new(0x86Cu), 0x83C6811

    m_enable = enable;                                  // after m_field1120 read it

    // 0x83C681D..0x83C6836. 1024 is the "no timer" sentinel; getIdFromName returns the same value.
    for (int i = 0; i <= 31; ++i)
    {
        m_currentTimer[i]   = 0;
        m_currentTimerId[i] = 1024;
    }

    // 0x83C6838..0x83C684D. m_currentThread is 0 here, so this re-writes slot 0 of both arrays -
    // the second store to m_currentTimerId[0] is redundant in the emitted code too.
    m_currentTimerId[m_currentThread] = 1024;
    m_currentTimer[m_currentThread]   = m_rootTimer;

    // Register the root timer name.
    createNewTimerId(globalTimerName);

    // 0x83C6862..0x83C686A. No null check on g_system, and there is none in the binary either -
    // main() constructs it long before ClassManager::registerSingleton runs.
    g_system->resetExactTime();
}

// Preserves the empty destructor: raw timer/formatter allocations are not deleted.
// The destructor slots remain last after reportToFile; ELF and MSVC emit different destructor-slot counts.
Profiler::~Profiler()
{
}

// the IBase quartet - vtable +0x00..+0x0C.

// No return value materialised - void, matching IBase.h.
void Profiler::addRef()
{
    ++m_refCount;
}


int Profiler::getRef()
{
    return m_refCount;
}


// Releases one reference, deleting this profiler at zero. Returns the remaining count.
int Profiler::release()
{
    int refs = --m_refCount;
    if (refs == 0)
        delete this;
    return refs;
}

// Both ids are loaded from memory (ds:_ZN4dice3hfe9IID_IBaseE and
// ds:_ZN4dice3hfe19IID_IProfilerClientE), not immediates - they are real globals, which is why
// Core/Ids.h models them as constants rather than an enum.

//     cmp edx, IID_IBase / mov eax, ecx / jz done
//     xor eax, eax / cmp edx, IID_IProfilerClient / cmovz eax, ecx

// Note what is absent: no CID case, no queryImplementation. This class answers two interfaces only.
void* Profiler::queryInterface(unsigned int iid) const
{
    if (iid == IID_IBase)
        return const_cast<Profiler*>(this);

    if (iid == IID_IProfilerClient)
        return const_cast<Profiler*>(this);

    return 0;
}

// Instrumentation slots +0x10..+0x38: the ELF disables methods that the PE implements.

void Profiler::startGlobalTimer()                       // +0x10  ELF 0x083C7080 is empty
{
#if defined(_WIN32)
    // PE 0x458F50..0x458F85 publishes the thread even while profiling is disabled.
    profilerControlThread = ::GetCurrentThreadId();
    if (m_field1120)
    {
        // [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: profiler-windows-global-timers]
        // Recover the enabled global-timer transitions and reports from PE 0x458F50/0x457960.
        std::fprintf(stderr, "[FRONTIER] dice::hfe::Profiler::startGlobalTimer enabled instrumentation\n");
        std::fflush(stderr);
        std::abort();
    }
    m_enable = m_field1120;
#endif
}

void Profiler::stopGlobalTimer()                        // +0x14  0x83C7090,  5 B - empty
{
#if defined(_WIN32)
    // PE 0x457960 skips every effect while disabled.
    if (m_enable)
    {
        // [TEMP] [CHOSEN, not recovered] [RETIRE-WHEN: profiler-windows-global-timers]
        // Retire with the matching startGlobalTimer boundary after both complete PE bodies are recovered.
        std::fprintf(stderr, "[FRONTIER] dice::hfe::Profiler::stopGlobalTimer enabled instrumentation\n");
        std::fflush(stderr);
        std::abort();
    }
#endif
}

// [PLATFORM] BF2.exe 0x456310 (snapshots at 0x45640C..0x456430); ELF 0x083C7110 is empty.
void Profiler::startTimer(unsigned int& id, const char* name, float guardTime)
{
#if defined(_WIN32)
    if (::GetCurrentThreadId() != profilerControlThread)
        return;
    if (id == 1024 && name)
        id = createNewTimerId(name);
    Timer* const parent = m_currentTimer[m_currentThread];
    Timer* timer = parent->m_children[id];
    if (!timer)
    {
        timer = new Timer(id, guardTime);
        parent->m_children[id] = timer;
    }
    if (m_field1144)
        ++m_field1144;
    else
    {
        if (m_enablePageFaults)
            timer->m_field38 = systemInfo()->getNumberOfPageFaults();
        const unsigned long long ticks = profilerTicks();
        ++timer->m_field2C;
        timer->m_field00 = static_cast<unsigned int>(ticks);
        timer->m_field04 = static_cast<unsigned int>(ticks >> 32);
        if (m_currentThread >= 31)
            __debugbreak();
        ++m_currentThread;
        m_currentTimer[m_currentThread] = timer;
        m_currentTimerId[m_currentThread] = id;
        if (!m_timerInfo[id].enabled)
            ++m_field1144;
    }
    // Memory.dll Final exports 0x100022C0..0x100022F0 each return zero.
    // Their calls have no effects; the retired heap adapter is unnecessary.
    timer->m_totalBytesSnapshot = 0;
    timer->m_accumulatedBytesSnapshot = 0;
    timer->m_totalCallsSnapshot = 0;
    timer->m_accumulatedCallsSnapshot = 0;
#else
    (void)id; (void)name; (void)guardTime;
#endif
}

// [PLATFORM] BF2.exe 0x455AA0 (deltas at 0x455B8E..0x455BBB); ELF 0x083C7120 is empty.
void Profiler::stopTimer(unsigned int id)
{
#if defined(_WIN32)
    if (id == 1024 || ::GetCurrentThreadId() != profilerControlThread || !m_currentThread)
        return;
    if (static_cast<int>(m_field1144) > 1)
    {
        --m_field1144;
        return;
    }
    m_field1144 = 0;
    Timer* const timer = m_currentTimer[m_currentThread];
    m_currentTimerId[m_currentThread] = 1024;
    if (m_enablePageFaults)
        timer->m_field3C += systemInfo()->getNumberOfPageFaults() - timer->m_field38;
    const unsigned long long elapsed = profilerTicks() - profilerValue(timer->m_field00, timer->m_field04);
    const unsigned long long total = profilerValue(timer->m_field08, timer->m_field0C) + elapsed;
    timer->m_field08 = static_cast<unsigned int>(total);
    timer->m_field0C = static_cast<unsigned int>(total >> 32);
    unsigned long long minimum = profilerValue(timer->m_field10, timer->m_field14);
    if (minimum >= elapsed)
        minimum = elapsed;
    timer->m_field10 = static_cast<unsigned int>(minimum);
    timer->m_field14 = static_cast<unsigned int>(minimum >> 32);
    unsigned long long maximum = profilerValue(timer->m_field18, timer->m_field1C);
    if (maximum <= elapsed)
        maximum = elapsed;
    timer->m_field18 = static_cast<unsigned int>(maximum);
    timer->m_field1C = static_cast<unsigned int>(maximum >> 32);
    if (!(timer->m_field2C & 0x20))
    {
        const unsigned long long average = profilerValue(timer->m_field20, timer->m_field24) + maximum;
        timer->m_field20 = static_cast<unsigned int>(average);
        timer->m_field24 = static_cast<unsigned int>(average >> 32);
        ++timer->m_field28;
        timer->m_field18 = 0;
        timer->m_field1C = 0;
    }
    --m_currentThread;
    timer->m_totalBytesDelta -= timer->m_totalBytesSnapshot;
    timer->m_accumulatedBytesDelta -= static_cast<unsigned int>(timer->m_accumulatedBytesSnapshot);
    timer->m_totalCallsDelta -= timer->m_totalCallsSnapshot;
    timer->m_accumulatedCallsDelta -= timer->m_accumulatedCallsSnapshot;
#else
    (void)id;
#endif
}

// +0x20  0x83C7100, 5 B - empty. It does not write through `id`, so a caller's variable keeps
// whatever it held. [UNRESOLVED] return type: the frame materialises nothing, so void.
void Profiler::getTimerIdByName(const char* name, unsigned int& id)
{
    (void)name; (void)id;
}

// Accepts enable requests without changing state, matching the disabled profiler implementation.
void Profiler::setEnable(bool enable)
{
    (void)enable;
}

// +0x28  0x83CA130, 12 B. `movzx eax, byte ptr [eax+4]`.
// the slot BF2Engine::initEngine calls at 0x813929B, and the result is discarded there.
bool Profiler::getEnable()
{
    return m_enable;
}

// +0x2C  0x83C9E20, 5 B - empty. The slot Demo::beginMainLoop (0x8141CF0) and Demo::endMainLoop
// (0x8142EB3) call with `false`; Game/Main/demo.cpp records both as UNRESOLVED_slot0x2C.
void Profiler::pauseVTune(bool pause)
{
    (void)pause;
}

bool Profiler::getEnablePageFaults() const              // +0x30
{
    return m_enablePageFaults;
}

void Profiler::setEnablePageFaults(bool enable)         // +0x34
{
    m_enablePageFaults = enable;
}

// Forwards a full-depth report request. The current reportFile implementation returns true without writing a file.
bool Profiler::reportToFile(const std::string& fileName)
{
    return reportFile(fileName, 0.0f, 32, true);
}

// Returns the existing case-insensitive timer ID, or appends a new name.
// The caller must keep distinct names within the 512-entry capacity; no bounds check is performed.
unsigned int Profiler::createNewTimerId(const char* name)
{
    for (unsigned int i = 0; i < m_numTimers; ++i)
    {
        if (compareIgnoreCase(m_timerInfo[i].name, name) == 0)
            return i;
    }

    unsigned int id = m_numTimers;
    m_numTimers = id + 1;
    m_timerInfo[id].name = name;
    return id;
}


void Profiler::setEnableVTune(bool enable)
{
    m_enableVTune = enable;
}


bool Profiler::getEnableVTune()
{
    return m_enableVTune;
}

// Returns the existing disabled-feature message.
std::string Profiler::reportGuards()
{
    return std::string("Currently disabled. Will fix on demand. -JonasK");
}

// `xor eax, eax` only.
// [UNRESOLVED] the return type - a zeroed eax is equally bool, int or a pointer. bool chosen because
// the name reads as an operation that reports whether it did anything.
bool Profiler::applyCalibrationOnTimers(Timer* timer)
{
    (void)timer;
    return false;
}

// `xor eax, eax` and `xor edx, edx` - the return value is 64 bits wide, which is the
// only thing the body tells us about it. [UNRESOLVED] what it means.
unsigned long long Profiler::internalReport(Timer* timer, float totalTime, std::string indent,
                                            bool showAll, unsigned int depth, bool leaf)
{
    (void)timer; (void)totalTime; (void)indent; (void)showAll; (void)depth; (void)leaf;
    return 0;
}

void Profiler::getTimers(Timer* timer, std::map<unsigned long long, unsigned int>& out)
{                                                       // empty
    (void)timer; (void)out;
}

// `mov eax, 1` and return. It writes no file. Every caller - reportToFile at the
// vtable's last non-destructor slot included - is told the report succeeded.
bool Profiler::reportFile(const std::string& fileName, float totalTime, unsigned int depth,
                          bool showAll)
{
    (void)fileName; (void)totalTime; (void)depth; (void)showAll;
    return true;
}

void Profiler::clearTimers()                            // empty
{
}

void Profiler::enableTimer(unsigned int id)             // empty
{
    (void)id;
}

void Profiler::disableTimer(unsigned int id)            // empty
{
    (void)id;
}

void Profiler::enableVTuneForTimer(unsigned int id)     // empty
{
    (void)id;
}

void Profiler::disableVTuneForTimer(unsigned int id)    // empty
{
    (void)id;
}

// `xor eax, eax`.
Profiler::Timer* Profiler::findTimer(Timer* root, unsigned int id)
{
    (void)root; (void)id;
    return 0;
}

// `fldz` - the return value is left in ST0, which is what makes this float and not
// int.
float Profiler::getGuardTimeForTimer(unsigned int id)
{
    (void)id;
    return 0.0f;
}

void Profiler::setGuardTimeForTimer(unsigned int id, float guardTime)
{                                                       // empty
    (void)id; (void)guardTime;
}

void Profiler::enableGraphForTimer(unsigned int id, float a, float b, float c, float d)
{                                                       // empty
    (void)id; (void)a; (void)b; (void)c; (void)d;
}

void Profiler::disableGraphForTimer(unsigned int id)    // empty
{
    (void)id;
}

// `mov eax, 400h`. It never looks at the string.

// 1024 is the same sentinel the constructor loads into all 32 entries of m_currentTimerId, so the
// constant means "no such timer" - and every ...FromName wrapper below therefore forwards 1024 into
// a function that ignores it. Two layers of nothing, faithfully preserved.
unsigned int Profiler::getIdFromName(const std::string& name)
{
    (void)name;
    return 1024;
}

// The four ...FromName wrappers, 41 B each, all the same shape: call getIdFromName, then tail-jump
// (`jmp`, not `call`) into the id-taking function. The tail jump is what fixes the return type as
// void - the callee's void return becomes theirs.
void Profiler::enableTimerFromName(const std::string& name)
{
    enableTimer(getIdFromName(name));
}

void Profiler::disableTimerFromName(const std::string& name)
{
    disableTimer(getIdFromName(name));
}

void Profiler::enableVTuneForTimerFromName(const std::string& name)
{
    enableVTuneForTimer(getIdFromName(name));
}

void Profiler::disableVTuneForTimerFromName(const std::string& name)
{
    disableVTuneForTimer(getIdFromName(name));
}

// Returns empty report text because timer reporting is disabled.
std::string Profiler::listTimers()
{
    return std::string("");
}

std::string Profiler::reportPerTimer()
{
    return std::string("");
}

void Profiler::enableAllTimers()                        // empty
{
}

void Profiler::disableAllTimers()                       // empty
{
}

// empty. Which is why m_threads is always an empty map: this is its only writer.
// The whole ThreadInfo type, and the 92-byte map header the constructor allocates for it, exist to
// hold data nothing ever puts there.
void Profiler::registerThread(unsigned int a, unsigned int b, const std::string& name)
{
    (void)a; (void)b; (void)name;
}

void Profiler::unregisterThread(unsigned int id)        // empty
{
    (void)id;
}

// BF2.exe 0x00455DC0; dedicated PE 0x00439DF0. ELF 0x083C9FE0 is
// disabled instrumentation; the Windows report recursively accumulates nodes.
void Profiler::sumTimer(Timer** children, Timer* sum, int id)
{
#if defined(_WIN32)
    if (children[id])
    {
        const unsigned long long elapsed = profilerValue(sum->m_field08, sum->m_field0C)
            + profilerValue(children[id]->m_field08, children[id]->m_field0C);
        sum->m_field08 = static_cast<unsigned int>(elapsed);
        sum->m_field0C = static_cast<unsigned int>(elapsed >> 32);
        sum->m_field2C += children[id]->m_field2C;
        sum->m_field3C += children[id]->m_field3C;
        if (profilerValue(sum->m_field10, sum->m_field14) >=
            profilerValue(children[id]->m_field10, children[id]->m_field14))
        {
            sum->m_field10 = children[id]->m_field10;
            sum->m_field14 = children[id]->m_field14;
        }
        if (profilerValue(sum->m_field18, sum->m_field1C) <=
            profilerValue(children[id]->m_field18, children[id]->m_field1C))
        {
            sum->m_field18 = children[id]->m_field18;
            sum->m_field1C = children[id]->m_field1C;
        }
        sum->m_field28 = 0;
        sum->m_accumulatedCallsDelta += children[id]->m_accumulatedCallsDelta;
        sum->m_accumulatedBytesDelta += children[id]->m_accumulatedBytesDelta;
        sum->m_totalCallsDelta += children[id]->m_totalCallsDelta;
        sum->m_totalBytesDelta += children[id]->m_totalBytesDelta;
    }
    for (int i = 0; i < 512; ++i)
    {
        if (children[i] && children[i]->m_children)
            sumTimer(children[i]->m_children, sum, id);
    }
#else
    // ELF 0x083C9FE0: disabled instrumentation, with no child reads or writes.
    (void)children; (void)sum; (void)id;
#endif
}

void Profiler::drawGraph()                              // empty
{
}

// Profiler::TimerInfo

// Starts each timer slot enabled with VTune off; other bits remain untouched by bitfield writes.
Profiler::TimerInfo::TimerInfo()
    : name(0)
    , enabled(true)
    , vtune(false)
{
}

// Initializes the timer and child table. Several unused fields remain uninitialized;
// callers must not read them before a writer supplies their values.
Profiler::Timer::Timer()
    : m_field00(0)
    , m_field04(0)
    , m_field08(0)
    , m_field0C(0)
    , m_field10(-1)
    , m_field14(0)
    , m_field18(0)
    , m_field1C(0)
    , m_field20(0)
    , m_field24(0)
    , m_field28(0)
    , m_field2C(0)
    , m_id(0)
    , m_guardTime(0.0f)
    , m_field68(10.0f)
{
    for (int i = 0; i <= 511; ++i)                      // 0x83C61F0 loop, `cmp eax, 1FFh / jbe`
        m_children[i] = 0;

    clear();                                            // tail jump at 0x83C6206
}

// Initializes a timer with the requested ID and guard time.
Profiler::Timer::Timer(unsigned int id, float guardTime)
    : m_field00(0)
    , m_field04(0)
    , m_field08(0)
    , m_field0C(0)
    , m_field10(-1)
    , m_field14(0)
    , m_field18(0)
    , m_field1C(0)
    , m_field20(0)
    , m_field24(0)
    , m_field28(0)
    , m_field2C(0)
    , m_id(id)                                          // 0x30 <- arg 1
    , m_guardTime(guardTime)                            // 0x34 <- arg 2
    , m_field38(0)
    , m_field3C(0)
    , m_field68(10.0f)
{
    for (int i = 0; i <= 511; ++i)
        m_children[i] = 0;

    clear();
}

// 0x83C62B0 (D2) / 0x83C6300 (D1), 80 B. Recursive delete of the child table, and nothing else - the
// slots are not nulled on the way out, which is fine only because the node is being destroyed.
Profiler::Timer::~Timer()
{
    for (int i = 0; i <= 511; ++i)
    {
        if (m_children[i])
            delete m_children[i];
    }
}

// BF2.exe 0x00455500; dedicated PE 0x00439520; ELF 0x083C6350.
// Resets measurements in shipped order, preserving snapshots and configuration.
void Profiler::Timer::clear()
{
    m_field3C = 0;
    m_field08 = 0;
    m_field0C = 0;
    m_field2C = 0;
    m_field10 = -1;
    m_field14 = 0;
    m_field18 = 0;
    m_field1C = 0;
    m_field20 = 0;
    m_field24 = 0;
    m_field28 = 0;
    m_totalBytesDelta = 0;
    m_accumulatedBytesDelta = 0;
    m_totalCallsDelta = 0;
    m_accumulatedCallsDelta = 0;

    for (int i = 0; i <= 511; ++i)                      // 0x83C63D0 loop
    {
        if (m_children[i])
            m_children[i]->clear();
    }
}

// BF2.exe 0x00455980; dedicated PE 0x004395A0; ELF 0x083C6EE0.
// The first loop pass is excluded from the measured interval; both PEs optimize the empty loop away.
void Profiler::doCalibration()
{
    if (m_calibrationResult)
        return;
    g_system->getWallClockTime();
    unsigned long long start = 0;
    const unsigned long long limit = m_calibrationIterations + 1;
    for (unsigned long long i = 0; i < limit; ++i) {
        if (i == 1)
            start = profilerTicks();
    }
    m_calibrationResult = profilerTicks() - start;
}

// ELF 0x083C6FF0 waits strictly past each one-millisecond TSC deadline.
void Profiler::testCalibration(int iterations)
{
    const unsigned long long interval = g_system->m_cpuTicksPerSecond / 1000;
    for (int i = 0; i < iterations; ++i) {
        const unsigned long long end = profilerTicks() + interval;
        while (profilerTicks() <= end) {}
    }
}

// ELF 0x083C7310; text at 0x088D12E3..0x088D13C6 and 0x088D14E8..0x088D1590.
void Profiler::reportSummary()
{
    if (m_field1114 && (m_rootTimer->m_field08 || m_rootTimer->m_field0C)) {
        System* system = g_system;
        Timer* timer = m_rootTimer;
        const double minTime = (static_cast<double>(profilerValue(timer->m_field10, timer->m_field14)) /
                                static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
        double maxTime = (static_cast<double>(profilerValue(timer->m_field18, timer->m_field1C)) /
                          static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
        if (timer->m_field28)
            maxTime = (static_cast<double>(profilerValue(timer->m_field20, timer->m_field24) / timer->m_field28) /
                       static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
        const double seconds = ((static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                                 static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) / 1000.0;
        const unsigned int frames = m_field1114;
        const unsigned int ticks = m_field1118;
        const double averageFps = static_cast<double>(frames) / seconds;
        const double minFps = 1000.0 / maxTime;
        const double maxFps = 1000.0 / minTime;
        const double ticksPerFrame = static_cast<double>(ticks) / frames;
        double overhead = static_cast<double>((profilerValue(m_field1124, m_field1128) * 1000) /
                                               m_calibrationIterations);
        overhead = (overhead / static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
        m_reportFormatter->infoNode("Time spent per complete scope profiler start/stop (microsecs)", overhead);
        overhead = static_cast<double>((m_calibrationResult * 1000) / m_calibrationIterations);
        overhead = (overhead / static_cast<double>(g_system->m_cpuTicksPerSecond)) * 1000.0;
        m_reportFormatter->infoNode("Time spent per profiler start/stop (microsecs)", overhead);
        m_reportFormatter->infoNode("------------------", "");
        m_reportFormatter->infoNode("PageFaults total: ", static_cast<double>(m_rootTimer->m_field3C));
        m_reportFormatter->infoNode("PageFaults/Sec:   ", static_cast<double>(m_rootTimer->m_field3C) / seconds);
        m_reportFormatter->infoNode("Frames:           ", static_cast<double>(m_field1114));
        m_reportFormatter->infoNode("NumTicksPerFrame: ", ticksPerFrame);
        m_reportFormatter->infoNode("Seconds:          ", seconds);
        m_reportFormatter->infoNode("------------------", "");
        m_reportFormatter->infoNode("Average fps:      ", averageFps);
        m_reportFormatter->infoNode("Min     fps:      ", minFps);
        m_reportFormatter->infoNode("Max     fps:      ", maxFps);
        m_reportFormatter->infoNode("------------------", "");
        m_reportFormatter->infoNode("Average ms/frame: ", (seconds * 1000.0) / m_field1114);
        m_reportFormatter->infoNode("Min     ms/frame: ", minTime);
        m_reportFormatter->infoNode("Max     ms/frame: ", maxTime);
        m_reportFormatter->infoNode("------------------", "");
    } else {
        m_field1114 = 1;
    }

    if (eventManager) {
        std::vector<std::pair<std::string, std::string> > info;
        eventManager->postEvent(static_cast<EventCategory>(5), 9, &info, 0.0f);
        for (unsigned int i = 0; i < info.size(); ++i)
            m_reportFormatter->infoNode(std::string(info[i].first.c_str()),
                                        std::string(info[i].second.c_str()));
    }
}

// ELF 0x083C8160. The six destinations follow the instructions even where labels appear reversed.
void Profiler::reportProcessAndThreads()
{
    m_reportFormatter->beginThreads();
    ReportThreadInfo info;
    info.name = "Process";
    info.id = 0;
    float time = static_cast<float>(m_processTime1168 / 10000);
    const unsigned int frameCount = m_field1114;
    // The first divide uses the exact uint count still in x87; the second reloads its float spill.
    const float frames = static_cast<float>(frameCount);
    info.kernelTime = static_cast<float>(static_cast<double>(time) / frameCount);
    info.kernelTimeMin = static_cast<float>(m_processTime1178 / 10000);
    info.kernelTimeMax = static_cast<float>(m_processTime1188 / 10000);
    time = static_cast<float>(m_processTime1170 / 10000);
    info.userTime = time / frames;
    info.userTimeMin = static_cast<float>(m_processTime1180 / 10000);
    info.userTimeMax = static_cast<float>(m_processTime1190 / 10000);
    m_reportFormatter->reportThread(info);
    std::set<int> reported;
    for (std::map<unsigned int, ThreadInfo>::iterator it = m_threads.begin(); it != m_threads.end(); ++it) {
        ThreadInfo& thread = it->second;
        if (thread.m_name.compare("UnknownThread") != 0) {
            info.name = thread.m_name.c_str();
            info.id = thread.m_id;
            time = static_cast<float>(thread.m_time18 / 10000);
            const unsigned int threadFrameCount = m_field1114;
            const float threadFrames = static_cast<float>(threadFrameCount);
            info.kernelTime = static_cast<float>(static_cast<double>(time) / threadFrameCount);
            info.kernelTimeMin = static_cast<float>(thread.m_time28 / 10000);
            info.kernelTimeMax = static_cast<float>(thread.m_time38 / 10000);
            time = static_cast<float>(thread.m_time20 / 10000);
            info.userTime = time / threadFrames;
            info.userTimeMin = static_cast<float>(thread.m_time30 / 10000);
            info.userTimeMax = static_cast<float>(thread.m_time40 / 10000);
            m_reportFormatter->reportThread(info);
            reported.insert(thread.m_id);
        }
    }
    for (std::map<unsigned int, ThreadInfo>::iterator it = m_threads.begin(); it != m_threads.end(); ++it) {
        ThreadInfo& thread = it->second;
        if (reported.find(thread.m_id) == reported.end() && thread.m_name.compare("UnknownThread") == 0) {
            info.name = thread.m_name.c_str();
            info.id = thread.m_id;
            time = static_cast<float>(thread.m_time18 / 10000);
            const unsigned int threadFrameCount = m_field1114;
            const float threadFrames = static_cast<float>(threadFrameCount);
            info.kernelTime = static_cast<float>(static_cast<double>(time) / threadFrameCount);
            info.kernelTimeMin = static_cast<float>(thread.m_time28 / 10000);
            info.kernelTimeMax = static_cast<float>(thread.m_time38 / 10000);
            time = static_cast<float>(thread.m_time20 / 10000);
            info.userTime = time / threadFrames;
            info.userTimeMin = static_cast<float>(thread.m_time30 / 10000);
            info.userTimeMax = static_cast<float>(thread.m_time40 / 10000);
            m_reportFormatter->reportThread(info);
        }
    }
    m_reportFormatter->endThreads();
}

// ELF 0x083C8920; reciprocal normalization, integer max-time averaging and signed memory samples.
void Profiler::reportCounters(float totalTime, unsigned int depth, bool perFrame)
{
    System* system = g_system;
    Timer* timer = m_rootTimer;
    double divisor = ((static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                       static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) / 1000.0;
    if (perFrame)
        divisor = static_cast<double>(m_field1114);
    const double inverseDivisor = 1.0 / divisor;
    double inverseTicks = 0.0;
    if (m_field1118)
        inverseTicks = 1.0 / static_cast<double>(m_field1118);
    ReportTimerInfo info = {};
    info.name = "Global Timer";
    info.pageFaults = timer->m_field3C;
    timer = m_rootTimer;
    info.timePerFrame = (static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                         static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0 * inverseDivisor;
    info.timePerTick = (static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                        static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0 * inverseTicks;
    info.timePerCall = ((static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                         static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) / timer->m_field2C;
    info.callsPerTick = static_cast<double>(m_rootTimer->m_field2C) * inverseTicks;
    info.callsPerFrame = static_cast<double>(m_rootTimer->m_field2C) * inverseDivisor;
    timer = m_rootTimer;
    const double minTime = (static_cast<double>(profilerValue(timer->m_field10, timer->m_field14)) /
                            static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    double maxTime = (static_cast<double>(profilerValue(timer->m_field18, timer->m_field1C)) /
                      static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    if (timer->m_field28)
        maxTime = (static_cast<double>(profilerValue(timer->m_field20, timer->m_field24) / timer->m_field28) /
                   static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    const double frames = static_cast<double>(m_field1114);
    info.allocationCalls = static_cast<double>(static_cast<int>(timer->m_accumulatedCallsDelta)) / frames;
    info.allocatedMemory = static_cast<double>(static_cast<int>(m_rootTimer->m_accumulatedBytesDelta)) / frames;
    info.allocationCallIncrease = static_cast<double>(static_cast<int>(m_rootTimer->m_totalCallsDelta)) / frames;
    info.globalPercent = 100.0;
    info.allocatedMemoryIncrease = static_cast<double>(static_cast<int>(m_rootTimer->m_totalBytesDelta)) / frames;
    info.minTime = minTime;
    info.maxTime = maxTime;
    m_reportFormatter->beginNode(info);
    const unsigned long long sum = internalReport(m_rootTimer, totalTime, std::string(""), perFrame, depth, false);
    if (sum && (m_rootTimer->m_field08 || m_rootTimer->m_field0C)) {
        double percent = static_cast<double>((sum * 100) /
            profilerValue(m_rootTimer->m_field08, m_rootTimer->m_field0C));
        if (percent > 100.0)
            percent = 100.0;
        m_reportFormatter->reportCounterSummary("Global Timer", 0, percent);
    }
    m_reportFormatter->endNode();
}

// BF2.exe 0x00456440; dedicated PE 0x0043A120; ELF 0x083C8F00.
void Profiler::internalReportPerTimer()
{
    const double inverseFrames = 1.0 / static_cast<double>(m_field1114);
    double inverseTicks = 0.0;
    if (m_field1118)
        inverseTicks = 1.0 / static_cast<double>(m_field1118);
    System* system = g_system;
    Timer* timer = m_rootTimer;
    const double minTime = (static_cast<double>(profilerValue(timer->m_field10, timer->m_field14)) /
                            static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    double maxTime = (static_cast<double>(profilerValue(timer->m_field18, timer->m_field1C)) /
                      static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    if (timer->m_field28)
        maxTime = (static_cast<double>(profilerValue(timer->m_field20, timer->m_field24) / timer->m_field28) /
                   static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
    ReportTimerInfo info = {};
    info.name = "Global Timer";
    info.pageFaults = timer->m_field3C;
    timer = m_rootTimer;
    info.timePerCall = ((static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                         static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) / timer->m_field2C;
    timer = m_rootTimer;
    info.timePerFrame = (static_cast<double>(profilerValue(timer->m_field08, timer->m_field0C)) /
                         static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0 * inverseFrames;
    info.callsPerFrame = static_cast<double>(timer->m_field2C) * inverseFrames;
    info.callsPerTick = static_cast<double>(m_rootTimer->m_field2C) * inverseTicks;
    info.minTime = minTime;
    info.maxTime = maxTime;
    m_reportFormatter->beginNode(info);
    m_reportFormatter->endNode();
    for (int id = 0; id < 512; ++id) {
        Timer sum;
        if (m_rootTimer->m_children)
            sumTimer(m_rootTimer->m_children, &sum, id);
        system = g_system;
        if (sum.m_field08 || sum.m_field0C) {
            const double minTime = (static_cast<double>(profilerValue(sum.m_field10, sum.m_field14)) /
                                    static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
            double maxTime = (static_cast<double>(profilerValue(sum.m_field18, sum.m_field1C)) /
                              static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
            if (sum.m_field28)
                maxTime = (static_cast<double>(profilerValue(sum.m_field20, sum.m_field24) / sum.m_field28) /
                           static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0;
            ReportTimerInfo info = {};
            info.id = id;
            info.name = m_timerInfo[id].name;
            info.pageFaults = sum.m_field3C;
            info.timePerTick = (static_cast<double>(profilerValue(sum.m_field08, sum.m_field0C)) /
                                static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0 * inverseTicks;
            info.callsPerTick = inverseTicks * static_cast<double>(sum.m_field2C);
            info.timePerFrame = (static_cast<double>(profilerValue(sum.m_field08, sum.m_field0C)) /
                                 static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0 * inverseFrames;
            info.callsPerFrame = inverseFrames * static_cast<double>(sum.m_field2C);
            info.globalPercent = (((static_cast<double>(profilerValue(sum.m_field08, sum.m_field0C)) /
                                    static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) /
                                  ((static_cast<double>(profilerValue(m_rootTimer->m_field08, m_rootTimer->m_field0C)) /
                                    static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0)) * 100.0;
            info.timePerCall = ((static_cast<double>(profilerValue(sum.m_field08, sum.m_field0C)) /
                                 static_cast<double>(system->m_cpuTicksPerSecond)) * 1000.0) / sum.m_field2C;
            const double frames = static_cast<double>(m_field1114);
            info.allocationCalls = static_cast<double>(static_cast<int>(sum.m_accumulatedCallsDelta)) / frames;
            info.allocatedMemory = static_cast<double>(static_cast<int>(sum.m_accumulatedBytesDelta)) / frames;
            info.allocationCallIncrease = static_cast<double>(static_cast<int>(sum.m_totalCallsDelta)) / frames;
            info.allocatedMemoryIncrease = static_cast<double>(static_cast<int>(sum.m_totalBytesDelta)) / frames;
            info.minTime = minTime;
            info.maxTime = maxTime;
            m_reportFormatter->beginNode(info);
            m_reportFormatter->endNode();
        }
    }
}

// ELF 0x083C71C0. Probes guard names from 01, then appends the report to the first absent name.
bool Profiler::reportFileGuards()
{
    std::string fileName;
    int index = 1;
    do {
        fileName = formatString("ProfilerGuard%02d.txt", index);
        ++index;
    } while (io::fileManager->fileExists(fileName));
    const std::string report = reportGuards();
    return io::fileManager->writeFile(fileName, report.c_str(),
                                     static_cast<unsigned int>(report.size()), true);
}

// ELF 0x083C9710 returns a string through hidden return storage and selects the formatter first.
std::string Profiler::generateReport(float totalTime, unsigned int depth, bool xml)
{
    m_reportFormatter = xml ? static_cast<ReportFormatter*>(m_xmlFormatter)
                            : static_cast<ReportFormatter*>(m_plainFormatter);
    if (!m_rootTimer->m_field2C)
        return std::string("No profiling data available\n"); // ELF data 0x088D12A4

    m_reportFormatter->beginReport();
    m_reportFormatter->beginHeader("Summary", "");
    reportSummary();
    m_reportFormatter->endHeader();
    m_reportFormatter->beginHeader("Profile per Frame", "");
    reportCounters(totalTime, depth, true);
    m_reportFormatter->endHeader();
    m_reportFormatter->beginHeader("Report per Timer", "");
    internalReportPerTimer();
    m_reportFormatter->endHeader();
    m_reportFormatter->beginHeader("Process and Threads", "");
    reportProcessAndThreads();
    m_reportFormatter->endHeader();
    m_reportFormatter->endReport();
    return m_reportFormatter->getReport();
}

// ELF 0x083C9AB0. The named reportFile overload remains a shipped no-op after name selection.
bool Profiler::reportFile(float totalTime, unsigned int depth, bool showAll)
{
    std::string fileName;
    int fps = 0;
    if (m_rootTimer->m_field08 || m_rootTimer->m_field0C) {
        const double seconds = ((static_cast<double>(profilerValue(m_rootTimer->m_field08, m_rootTimer->m_field0C)) /
                                 static_cast<double>(g_system->m_cpuTicksPerSecond)) * 1000.0) / 1000.0;
        fps = static_cast<int>(static_cast<double>(m_field1114) / seconds);
    }
    std::string date = systemInfo()->getDateTimeString();
    for (;;) {
        const std::string::size_type pos = date.find_first_not_of("0123456789");
        if (pos == std::string::npos)
            break;
        date.replace(pos, 1, "", 0);
    }
    int index = 0;
    do {
        if (index == 0)
            fileName = formatString("%sProfile%d_%s_fps%d.txt", "Logs/profiler/", 3153,
                                    date.c_str(), fps);
        else
            fileName = formatString("%sProfile%d_%s_fps%d_%d.txt", "Logs/profiler/", 3153,
                                    date.c_str(), fps, index);
        ++index;
    } while (io::fileManager->fileExists(fileName));
    return reportFile(fileName, totalTime, depth, showAll);
}

} // namespace hfe
} // namespace dice
