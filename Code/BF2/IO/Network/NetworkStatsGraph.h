// Typed graph views used by NetworkStats.cpp. Interface names [INFERRED].
#ifndef IO_NETWORK_NETWORKSTATSGRAPH_H
#define IO_NETWORK_NETWORKSTATSGRAPH_H
#include "../../Core/IBase.h"
#include <string>

namespace dice { namespace hfe { namespace io {

// ELF initGraphs 0x08471BE0 uses these slots. The matching renderer implementations
// are RendDX9 PE tables 0x1020C7E8 (line) and 0x1020C978 (block). No destructor slots.
class NetworkLineGraph : public IBase
{
public:
    virtual void setRect(const float*) = 0;                     // +10
    virtual void setColour(unsigned int) = 0;                   // +14
    virtual void setName(const std::string&) = 0;               // +18
    virtual void setBounds(float, float) = 0;                   // +1C
    virtual void resetExtrema() = 0;                            // +20
    virtual void draw() = 0;                                    // +24
    virtual void setFlag05(unsigned char) = 0;                  // +28
    virtual unsigned char getFlag05() const = 0;                // +2C
    virtual void clearLegend() = 0;                             // +30
    virtual void addLegend(const std::string&, unsigned int) = 0;// +34
    virtual void setLegendPosition(int, int) = 0;               // +38
    virtual void setHistorySize(int) = 0;                       // +3C
    virtual int addSample(float) = 0;                           // +40
    virtual void setColors(unsigned int, unsigned int, unsigned int) = 0; // +44
    virtual void setAutoScale(unsigned char) = 0;               // +48
    virtual bool setRange(float, float) = 0;                    // +4C
    virtual void setEnabled(unsigned char) = 0;                 // +50
    virtual bool setByte41(unsigned char) = 0;                  // +54
    virtual void setDrawValue(unsigned char) = 0;               // +58
    virtual unsigned char getDrawValue() const = 0;             // +5C
    virtual void setValuePosition(int, int) = 0;                // +60
    virtual void setValueSuffix(const std::string&) = 0;         // +64
};

class NetworkBlockGraph : public IBase
{
public:
    virtual bool setRect(const float*) = 0;                     // +10
    virtual void setColor(unsigned int) = 0;                    // +14
    virtual void setName(const std::string&) = 0;                // +18
    virtual void setRange(float, float) = 0;                     // +1C
    virtual void reset() = 0;                                   // +20
    virtual void draw() = 0;                                    // +24
    virtual void setEnabled(unsigned char) = 0;                 // +28
    virtual unsigned char enabled() const = 0;                  // +2C
    virtual void clearLegend() = 0;                             // +30
    virtual void addLegend(const std::string&, unsigned int) = 0;// +34
    virtual void setLegendPosition(int, int) = 0;                // +38
    virtual void initialize(int, int) = 0;                      // +3C
    virtual void addSamples(const float*) = 0;                  // +40
    virtual void setColors(const unsigned int*) = 0;            // +44
};

// Only the used prefix is declared; the renderer also has remove/draw methods.
class NetworkGraphRenderer : public IBase
{
public:
    virtual void addGraph(IBase*) = 0;                          // +10
};
} } }
#endif
