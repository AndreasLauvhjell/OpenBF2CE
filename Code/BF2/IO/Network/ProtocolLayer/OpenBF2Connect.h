// [CHOSEN, not recovered] The OpenBF2 connect-handshake extension: an OpenBF2 client appends a marker
// to the protocol-layer connect request, and an OpenBF2 server answers with its simulation tick rate
// appended to the connect accept. Own-use change, no upstream issue; design in
// META\notes\server\tickrate-phase2-design.md.
//
// Compatibility: the retail server reads exactly six fields from the connect request and the retail
// client exactly three from the connect accept, then only test the stream's error flag; bits after
// them are never read (bf2 ELF NetServer::handleConnectRequest, BF2.exe NetClient::handleConnectAccept).
// The server appends to the accept only for a client that sent the marker. The connect accept is the
// first packet of a connection, so the rate is known before the map loads.
#ifndef IO_NETWORK_PROTOCOLLAYER_OPENBF2CONNECT_H
#define IO_NETWORK_PROTOCOLLAYER_OPENBF2CONNECT_H

#include "../../BitStream.h"

namespace dice {
namespace hfe {
namespace io {
namespace openbf2_connect {

// "OBF2" read as a little-endian 32-bit value.
const unsigned int kMagic   = 0x3246424Fu;
const unsigned int kVersion = 1;

// Tick-rate bits in the request's supported-rate mask.
const unsigned int kRate30  = 1u << 0;
const unsigned int kRate60  = 1u << 1;
const unsigned int kRate120 = 1u << 2;
const unsigned int kRate240 = 1u << 3;
const unsigned int kRate480 = 1u << 4;

// Request extension: magic (32), version (8), supported-rate mask (8).
const unsigned int kRequestBits = 48;
// Accept extension: magic (32), version (8), ticks per second (16). The rate field has been 8 bits wide in
// version 1, which cannot hold 480; version 2 widens it to 16 bits. A client reads only version 2.
const unsigned int kAcceptVersion = 2;
const unsigned int kAcceptBits  = 56;

/// The mask bit for a tick rate; 0 for an unknown rate.
inline unsigned int rateBit(int ticksPerSecond)
{
    return ticksPerSecond == 30 ? kRate30 : ticksPerSecond == 60 ? kRate60
         : ticksPerSecond == 120 ? kRate120 : ticksPerSecond == 240 ? kRate240
         : ticksPerSecond == 480 ? kRate480 : 0u;
}

/// Client: appends the marker and the rates this client supports to a connect request.
inline void writeRequest(BitStream* stream)
{
    unsigned int magic = kMagic, version = kVersion, rates = kRate30 | kRate60 | kRate120 | kRate240 | kRate480;
    stream->writeBits(&magic, 32);
    stream->writeBits(&version, 8);
    stream->writeBits(&rates, 8);
}

/// Server: reads the request extension if the packet carries one. Returns false (and leaves the
/// stream's error flag clear) for a retail request or a wrong magic.
inline bool readRequest(BitStream* stream, unsigned int& rates)
{
    rates = 0;
    if (stream->getReadBitsLeft() < kRequestBits)
        return false;
    unsigned int magic = 0, version = 0, mask = 0;
    stream->readBits(&magic, 32);
    stream->readBits(&version, 8);
    stream->readBits(&mask, 8);
    if (magic != kMagic || version < 1)
        return false;
    rates = mask;
    return true;
}

/// Server: appends the tick rate to a connect accept (only for a client that sent the marker).
inline void writeAccept(BitStream* stream, int ticksPerSecond)
{
    unsigned int magic = kMagic, version = kAcceptVersion, rate = static_cast<unsigned int>(ticksPerSecond);
    stream->writeBits(&magic, 32);
    stream->writeBits(&version, 8);
    stream->writeBits(&rate, 16);
}

/// Client: reads the server's tick rate from a connect accept. Returns false for a retail or older
/// server (no extension), which runs at 30 Hz.
inline bool readAccept(BitStream* stream, int& ticksPerSecond)
{
    if (stream->getReadBitsLeft() < kAcceptBits)
        return false;
    unsigned int magic = 0, version = 0, rate = 0;
    stream->readBits(&magic, 32);
    stream->readBits(&version, 8);
    stream->readBits(&rate, 16);
    if (magic != kMagic || version < kAcceptVersion)
        return false;
    ticksPerSecond = static_cast<int>(rate);
    return true;
}

} // namespace openbf2_connect
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_NETWORK_PROTOCOLLAYER_OPENBF2CONNECT_H
