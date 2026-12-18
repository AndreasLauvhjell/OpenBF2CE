// [TEMP] [CHOSEN, not recovered] Content-free profiler report fixtures.
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#define private public
#include "../BF2/Core/Profiler.h"
#include "../BF2/Core/System.h"
#undef private
#include "../BF2/Core/ReportFormatter.h"
#include "../BF2/Core/EventManager.h"
#include "../BF2/IO/File/FileManager.h"
#include "profiler_reports_expected.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <clocale>
#include <limits>
#include <unistd.h>

namespace dice { namespace hfe {
System* g_system = nullptr;
EventManager* eventManager = nullptr;
namespace io { FileManager* fileManager = nullptr; }
} }
using namespace dice::hfe;

namespace {
int failures;
void check(bool condition, const char* name)
{
    if (!condition) {
        std::fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}
void text(const std::string& actual, const char* expected, const char* name)
{
    if (actual != expected) {
        check(false, name);
        std::fprintf(stderr, "Actual report:\n%s\nExpected report:\n%s\n", actual.c_str(), expected);
    }
}
struct Clock : System {
    int reads = 0;
    double getWallClockTime() override { return static_cast<double>(++reads); }
};

struct SummaryListener : IEventListener {
    unsigned int hits = 0;
    void handleEvent(EventCategory category, unsigned int id, EventNode*, void* data) override
    {
        check(category == ECCore && id == 9, "summary event route");
        ++hits;
        typedef std::pair<std::string, std::string> Pair;
        std::vector<Pair>& info = *static_cast<std::vector<Pair>*>(data);
        info.push_back(Pair("Machine", "A&B<C>D'E\"F"));
        info.push_back(Pair("Empty", ""));
        info.push_back(Pair(std::string("Cut\0Name", 8), std::string("Value\0Tail", 10)));
    }
};

Profiler::ThreadInfo thread(int id, const char* name)
{
    Profiler::ThreadInfo info = {};
    info.m_id = id;
    info.m_name = name;
    info.m_time18 = 129999;
    info.m_time20 = 169999;
    info.m_time28 = 20000;
    info.m_time30 = 30000;
    info.m_time38 = 50000;
    info.m_time40 = 60000;
    return info;
}

void seed(Profiler& profiler)
{
    Profiler::Timer& timer = *profiler.m_rootTimer;
    timer.m_field08 = 4000000;
    timer.m_field0C = 0;
    timer.m_field10 = 500000;
    timer.m_field14 = 0;
    timer.m_field18 = 1500000;
    timer.m_field1C = 0;
    timer.m_field20 = 2000001;
    timer.m_field24 = 0;
    timer.m_field28 = 3;
    timer.m_field2C = 8;
    timer.m_field3C = 3;
    timer.m_field54 = static_cast<unsigned int>(-8);
    timer.m_field58 = 16;
    timer.m_field5C = 12;
    timer.m_field60 = 20;
    profiler.m_field1114 = 4;
    profiler.m_field1118 = 8;
    profiler.m_field1124 = 20;
    profiler.m_field1128 = 0;
    profiler.m_calibrationResult = 10;
    profiler.m_calibrationIterations = 10;
    profiler.m_processTime1168 = 100001;
    profiler.m_processTime1170 = 200009;
    profiler.m_processTime1178 = 30000;
    profiler.m_processTime1180 = 40000;
    profiler.m_processTime1188 = 50000;
    profiler.m_processTime1190 = 60000;
    profiler.m_threads[1] = thread(42, "UnknownThread");
    profiler.m_threads[2] = thread(42, "Worker");
    profiler.m_threads[3] = thread(43, "UnknownThread");
    profiler.m_threads[4] = thread(42, "Another");
}

// Records numeric results without formatting, for unsigned-qword and rounding checks.
struct Numbers : PlainReportFormatter {
    ReportTimerInfo timer = {};
    ReportThreadInfo process = {};
    std::vector<std::pair<std::string, double> > values;
    void beginNode(const ReportTimerInfo& value) override { timer = value; }
    void endNode() override {}
    void reportThread(const ReportThreadInfo& value) override { process = value; }
    void infoNode(const std::string& name, double value) override { values.emplace_back(name, value); }
};
}

int main()
{
    alarm(30);
    std::setlocale(LC_ALL, "C");
    std::locale::global(std::locale::classic());
    Clock clock;
    g_system = &clock;
    Profiler profiler(false);
    check(clock.reads == 3, "advancing clock completes constructor calibration");
    clock.reads = 0;
    text(profiler.generateReport(1.0f, 2, false), "No profiling data available\n", "empty plain report");
    text(profiler.generateReport(1.0f, 2, true), "No profiling data available\n", "empty XML report");
    profiler.doCalibration();
    check(clock.reads == 1 && profiler.m_calibrationResult != 0, "calibration samples wall clock once");
    const unsigned long long measured = profiler.m_calibrationResult;
    profiler.doCalibration();
    check(clock.reads == 1 && profiler.m_calibrationResult == measured, "calibration cached");
    clock.m_cpuTicksPerSecond = 0;
    profiler.testCalibration(-1);
    profiler.testCalibration(0);
    profiler.testCalibration(2);
    check(clock.reads == 1, "testCalibration uses counter without wall-clock samples");
    clock.m_cpuTicksPerSecond = 1000000;
    profiler.testCalibration(2);
    seed(profiler);
    EventManager events;
    eventManager = &events;
    SummaryListener listener;
    check(events.registerEventHandler(ECCore, &listener, 0), "register summary listener");
    text(profiler.generateReport(1.0f, 2, false), expectedPlain, "whole plain report");
    text(profiler.generateReport(1.0f, 2, true), expectedXml, "whole XML report");
    text(profiler.generateReport(7.0f, 0, false), expectedPlain, "reused plain formatter");
    text(profiler.generateReport(7.0f, 0, true), expectedXml, "reused XML formatter");
    check(listener.hits == 4, "summary dispatch on every populated report");
    check(events.unregisterEventHandler(ECCore, &listener), "unregister summary listener");
    eventManager = nullptr;

    // ELF 0x083C8920 normalizes by seconds when false; zero tick count gives a zero reciprocal.
    profiler.m_field1118 = 0;
    profiler.m_rootTimer->m_field08 = 2000000;
    profiler.m_rootTimer->m_field28 = 0;
    profiler.m_reportFormatter = profiler.m_plainFormatter;
    profiler.m_reportFormatter->beginReport();
    profiler.reportCounters(17.0f, 3, false);
    text(profiler.m_reportFormatter->getReport(), expectedPerSecond, "whole seconds-normalized counter row");

    // ELF 0x083CB0D0 includes both a format newline and endl; beginReport preserves depth.
    PlainReportFormatter plain;
    ReportTimerInfo info = {};
    info.name = "Timer";
    info.id = 7;
    plain.beginNode(info);
    plain.beginReport();
    plain.beginNode(info);
    plain.reportCounterSummary("Timer", 7, 25.0);
    plain.endNode();
    plain.endNode();
    text(plain.getReport(), expectedNested, "whole nested rows and summary");

    Numbers numbers;
    profiler.m_reportFormatter = &numbers;
    profiler.m_threads.clear();
    profiler.m_field1114 = 16777217;
    profiler.m_processTime1168 = 167772160000ull;
    profiler.m_processTime1170 = 167772160000ull;
    profiler.reportProcessAndThreads();
    check(numbers.process.kernelTime == 0.999999940395355224609375f &&
          numbers.process.userTime == 1.0f, "thread frame-count spill rounding");
    profiler.m_field1114 = 4;
    profiler.m_rootTimer->m_field08 = 0;
    profiler.m_rootTimer->m_field0C = 0x80000000u;
    clock.m_cpuTicksPerSecond = 0x8000000000000000ull;
    profiler.reportCounters(1.0f, 2, false);
    check(numbers.timer.timePerFrame == 1000.0 && numbers.timer.timePerCall == 125.0,
          "unsigned high-bit elapsed ticks and frequency");
    profiler.m_field1114 = 0;
    profiler.reportSummary();
    check(profiler.m_field1114 == 1 && numbers.values.empty(), "empty summary sets one frame");

    delete profiler.m_rootTimer;
    delete profiler.m_plainFormatter;
    delete profiler.m_xmlFormatter;
    std::printf("Profiler diagnostics: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}
