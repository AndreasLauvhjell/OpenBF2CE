// Profiler report records and inline formatters. Header placement and member names [INFERRED].
// ELF ia-32: vtables 0x088D2580, 0x088D2420, 0x088D2480; construction in 0x083C6430.
// The concrete objects contain a stringstream at +4 (size 0xE8 in the original STL).
// Plain adds an int at +0xEC. Native streams retain their own ABI; these are reference offsets.
#ifndef CORE_REPORTFORMATTER_H
#define CORE_REPORTFORMATTER_H

#include "StringUtil.h"
#include <sstream>
#include <string>

namespace dice { namespace hfe {

// ELF 0x083C8920 zeroes 0x7C bytes and fills this record; 0x083CA620/0x083CAF10 read it.
struct ReportTimerInfo
{
    const char* name;                    // +0x00
    int id;                              // +0x04
    unsigned int pageFaults;              // +0x08
    double timePerTick;                   // +0x0C
    double callsPerTick;                  // +0x14
    double timePerFrame;                  // +0x1C
    double callsPerFrame;                 // +0x24
    double timePerCall;                   // +0x2C
    double minTime;                       // +0x34
    double maxTime;                       // +0x3C
    double guardTime;                     // +0x44
    double localPercent;                  // +0x4C
    double globalPercent;                 // +0x54
    double allocationCalls;               // +0x5C
    double allocatedMemory;               // +0x64
    double allocationCallIncrease;        // +0x6C
    double allocatedMemoryIncrease;       // +0x74
};

// ELF 0x083C8160 builds this record; 0x083CACF0/0x083CB4F0 promote its six floats to double.
struct ReportThreadInfo
{
    const char* name;                     // +0x00
    int id;                               // +0x04
    float userTime;                       // +0x08
    float userTimeMin;                    // +0x0C
    float userTimeMax;                    // +0x10
    float kernelTime;                     // +0x14
    float kernelTimeMin;                  // +0x18
    float kernelTimeMax;                  // +0x1C
};

// Formats a report as nested sections, timer nodes and thread rows.
class ReportFormatter
{
public:
    virtual ~ReportFormatter() {} // ELF 0x083CB5E0/0x083CB5F0
    virtual void beginReport() = 0;
    virtual void endReport() = 0;
    virtual void beginNode(const ReportTimerInfo&) = 0;
    virtual void reportCounterSummary(const char*, int, double) = 0;
    virtual void endNode() = 0;
    virtual void infoNode(const std::string&, double) = 0;
    virtual void infoNode(const std::string&, const std::string&) = 0;
    virtual void beginHeader(const std::string&, const std::string&) = 0;
    virtual void endHeader() = 0;
    virtual void beginThreads() = 0;
    virtual void reportThread(const ReportThreadInfo&) = 0;
    virtual void endThreads() = 0;
    virtual std::string getReport() const = 0;
};

class PlainReportFormatter : public ReportFormatter
{
public:
    PlainReportFormatter() : m_depth(0) {} // ELF 0x083C66F8..0x083C67F5
    // BF2.exe 0x004561E0; dedicated PE 0x0043D510; ELF D0 0x083CAE20.
    virtual ~PlainReportFormatter() {} // ELF 0x083CADF0/0x083CAE20

    // ELF 0x083CAE60/0x083CAF00; resetting the buffer does not reset nesting depth or stream flags.
    virtual void beginReport() { m_report.str(std::string("")); }
    virtual void endReport() {}

    // ELF 0x083CAF10; format data at 0x088D2260 and 0x088D14B8.
    virtual void beginNode(const ReportTimerInfo& info)
    {
        std::string indent;
        for (int i = 0; i < m_depth; ++i)
            indent.append("| ");
        const std::string row = formatString(
            "%-35s PF:%u {%3.4f ms/tick %3.2f c/tick} {%3.4f ms/f %3.2f c/f} %3.7f ms/call [%3.4f, %3.4f] guardTime %.1f ms %3.2f%% (%3.2f%%) MEM/f alloc %3.1f (%3.1f), calls %3.1f (%3.1f) ",
            info.name, info.pageFaults, info.timePerTick, info.callsPerTick,
            info.timePerFrame, info.callsPerFrame, info.timePerCall, info.minTime,
            info.maxTime, info.guardTime, info.localPercent, info.globalPercent,
            info.allocatedMemory, info.allocatedMemoryIncrease,
            info.allocationCalls, info.allocationCallIncrease);
        const std::string id = formatString("%-3d ", info.id);
        m_report << id << indent << row << std::endl;
        ++m_depth;
    }

    // ELF 0x083CB0D0, data 0x088D2320: the format's newline precedes an additional endl.
    virtual void reportCounterSummary(const char* name, int id, double percent)
    {
        std::string indent;
        for (int i = 0; i < m_depth - 1; ++i)
            indent.append("| ");
        const std::string row = formatString("%-35s                %3.2f%% (sum)\n", name, percent);
        const std::string number = formatString("%-3d ", id);
        m_report << number << indent << row << std::endl;
    }

    virtual void endNode() { --m_depth; } // ELF 0x083CB220

    // ELF 0x083CB2A0: default stream formatting, then virtual dispatch to the string overload.
    virtual void infoNode(const std::string& name, double value)
    {
        std::stringstream text;
        text << value;
        infoNode(name, text.str());
    }

    // BF2.exe 0x004570E0; bf2_w32ded.exe 0x0043DC70.
    virtual void infoNode(const std::string& name, const std::string& value) // ELF 0x083CB230
    {
        m_report << name;
        if (!value.empty())
            m_report << ": " << value;
        m_report << std::endl;
    }

    // BF2.exe 0x00457150; bf2_w32ded.exe 0x0043DCE0.
    virtual void beginHeader(const std::string& name, const std::string& value) // ELF 0x083CB450
    {
        m_report << std::endl << name;
        if (!value.empty())
            m_report << ": " << value;
        m_report << std::endl;
    }
    virtual void endHeader() {} // ELF 0x083CB4D0
    virtual void beginThreads() {} // ELF 0x083CB4E0

    virtual void reportThread(const ReportThreadInfo& info) // ELF 0x083CB4F0, data 0x088D2360
    {
        m_report << formatString(
            "%-25s %2x: userTime/f = %5.2fms [%5.2f, %5.2f], kernelTime/f = %5.2fms  [%5.2f, %5.2f]",
            info.name, static_cast<unsigned int>(info.id), static_cast<double>(info.userTime),
            static_cast<double>(info.userTimeMin), static_cast<double>(info.userTimeMax),
            static_cast<double>(info.kernelTime), static_cast<double>(info.kernelTimeMin),
            static_cast<double>(info.kernelTimeMax)) << std::endl;
    }
    virtual void endThreads() {} // ELF 0x083CB5A0
    virtual std::string getReport() const { return m_report.str(); } // ELF 0x083CB5B0

private:
    std::stringstream m_report; // +0x04
    int m_depth;                // +0xEC
};

// ELF 0x083C656E..0x083C66F2 constructs the stream with in|out, like PlainReportFormatter.
class XmlReportFormatter : public ReportFormatter
{
public:
    // BF2.exe 0x00455940; bf2_w32ded.exe 0x0043D0B0: scalar deleting forms.
    virtual ~XmlReportFormatter() {} // ELF 0x083CA1B0/0x083CA1E0
    virtual void beginReport() // ELF 0x083CA220, data 0x088D1478..0x088D1B60
    {
        m_report.str(std::string(""));
        m_report << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" << std::endl
            << "<Root schema=\"BF2Profiler 1.0\">" << std::endl
            << "<Columns>" << std::endl
            << "<Column name=\"Counter\" attribute=\"name\" align=\"Left\"/>" << std::endl
            << "<Column name=\"Id\" attribute=\"id\" align=\"Right\"/>" << std::endl
            << "<Column name=\"PageFaults\" attribute=\"pageFaults\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Time per Tick (ms)\" attribute=\"timePerTick\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Calls per Tick\" attribute=\"callsPerTick\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Time per Frame\" attribute=\"timePerFrame\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Calls per Frame\" attribute=\"callsPerFrame\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Average time per Call\" attribute=\"timePerCall\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Min Time\" attribute=\"minTime\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Max Time\" attribute=\"maxTime\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Guard Time\" attribute=\"guardTime\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Alloc Memory\" attribute=\"allocatedMemory\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Alloc Memory Increase\" attribute=\"allocatedMemoryIncrease\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Alloc Calls\" attribute=\"allocationCalls\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Alloc Call Inc\" attribute=\"allocationCallIncrease\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Local Percent\" attribute=\"localPercent\" align=\"Right\"/>" << std::endl
            << "<Column name=\"Global Percent\" attribute=\"globalPercent\" align=\"Right\"/>" << std::endl
            << "</Columns>" << std::endl << "<Nodes>" << std::endl;
    }
    virtual void endReport() // ELF 0x083CA5C0
    {
        m_report << "</Nodes>" << std::endl << "</Root>" << std::endl;
    }
    virtual void beginNode(const ReportTimerInfo& info) // ELF 0x083CA620, data 0x088D1BC0
    {
        m_report << formatString(
            "<Node name=\"%s\" id=\"%d\" pageFaults=\"%d\" timePerTick=\"%3.4lf\" callsPerTick=\"%3.2lf\" timePerFrame=\"%3.4lf\" callsPerFrame=\"%3.2lf\" timePerCall=\"%3.4lf\" minTime=\"%3.4lf\" maxTime=\"%3.4lf\" guardTime=\"%3.4lf\" allocatedMemory=\"%3.1lf\" allocatedMemoryIncrease=\"%3.1lf\" allocationCalls=\"%3.1lf\" allocationCallIncrease=\"%3.1lf\" localPercent=\"%3.2lf\" globalPercent=\"%3.2lf\" >",
            info.name, info.id, static_cast<int>(info.pageFaults), info.timePerTick,
            info.callsPerTick, info.timePerFrame, info.callsPerFrame, info.timePerCall,
            info.minTime, info.maxTime, info.guardTime, info.allocatedMemory,
            info.allocatedMemoryIncrease, info.allocationCalls, info.allocationCallIncrease,
            info.localPercent, info.globalPercent) << std::endl;
    }
    virtual void reportCounterSummary(const char* name, int id, double percent) // ELF 0x083CA710
    {
        m_report << formatString(
            "<Node name=\"%s summary\" id=\"%d\" pageFaults=\"\" timePerTick=\"\" callsPerTick=\"\" timePerFrame=\"\" callsPerFrame=\"\" timePerCall=\"\" minTime=\"\" maxTime=\"\" guardTime=\"\" allocatedMemory=\"\" allocatedMemoryIncrease=\"\" allocationCalls=\"\" allocationCallIncrease=\"\" localPercent=\"%3.2lf\" globalPercent=\"\" />",
            name, id, percent) << std::endl;
    }
    virtual void endNode() { m_report << "</Node>" << std::endl; } // ELF 0x083CA7A0
    virtual void infoNode(const std::string& name, double value) // ELF 0x083CABF0
    {
        beginHeader(name, formatString("%3.4lf", value));
        endHeader();
    }
    virtual void infoNode(const std::string& name, const std::string& value) // ELF 0x083CAC70
    {
        beginHeader(name, value);
        endHeader();
    }
    virtual void beginHeader(const std::string& name, const std::string& value) // ELF 0x083CA7E0
    {
        std::string escaped(value);
        replaceAll(&escaped, "&", "&amp;");
        replaceAll(&escaped, "<", "&lt;");
        replaceAll(&escaped, ">", "&gt;");
        replaceAll(&escaped, "'", "&apos;");
        replaceAll(&escaped, "\"", "&quot;");
        m_report << formatString(
            "<Node name=\"%s\" id=\"%s\" pageFaults=\"\" timePerTick=\"\" callsPerTick=\"\" timePerFrame=\"\" callsPerFrame=\"\" timePerCall=\"\" minTime=\"\" maxTime=\"\" guardTime=\"\" allocatedMemory=\"\" allocatedMemoryIncrease=\"\" allocationCalls=\"\" allocationCallIncrease=\"\" localPercent=\"\" globalPercent=\"\" >",
            name.c_str(), escaped.c_str()) << std::endl;
    }
    virtual void endHeader() { endNode(); } // ELF 0x083CABD0
    virtual void beginThreads() // ELF 0x083CACB0, data 0x088D1FA0
    {
        m_report << "<Node name=\"\" id=\"Thread Id\" pageFaults=\"\" timePerTick=\"User Time\" callsPerTick=\"User Time Min\" timePerFrame=\"User Time Max\" callsPerFrame=\"Kernel Time\" timePerCall=\"Kernel Time Min\" minTime=\"Kernel Time Max\" maxTime=\"\" guardTime=\"\" allocatedMemory=\"\" allocatedMemoryIncrease=\"\" allocationCalls=\"\" allocationCallIncrease=\"\" localPercent=\"\" globalPercent=\"\"> " << std::endl;
    }
    virtual void reportThread(const ReportThreadInfo& info) // ELF 0x083CACF0, data 0x088D2120
    {
        m_report << formatString(
            "<Node name=\"%s\" id=\"%d\" pageFaults=\"\" timePerTick=\"%3.4f\" callsPerTick=\"%3.4f\" timePerFrame=\"%3.4f\" callsPerFrame=\"%3.4f\" timePerCall=\"%3.4f\" minTime=\"%3.4f\" maxTime=\"\" guardTime=\"\" allocatedMemory=\"\" allocatedMemoryIncrease=\"\" allocationCalls=\"\" allocationCallIncrease=\"\" localPercent=\"\" globalPercent=\"\" />",
            info.name, info.id, static_cast<double>(info.userTime),
            static_cast<double>(info.userTimeMin), static_cast<double>(info.userTimeMax),
            static_cast<double>(info.kernelTime), static_cast<double>(info.kernelTimeMin),
            static_cast<double>(info.kernelTimeMax)) << std::endl;
    }
    virtual void endThreads() { endNode(); } // ELF 0x083CADA0
    virtual std::string getReport() const { return m_report.str(); } // ELF 0x083CADC0

private:
    std::stringstream m_report; // +0x04
};

} }
#endif
