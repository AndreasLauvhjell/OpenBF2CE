// Exact byte-count checks for native stream serialization. Header placement [INFERRED].
#ifndef IO_STREAM_SAFESTREAMUTIL_H
#define IO_STREAM_SAFESTREAMUTIL_H

#include <iosfwd>
#include <string>

namespace dice { namespace hfe { namespace io {
class IStream;

// Transfers one native value without retrying or converting byte order.
bool safeWrite(IStream*, bool);
bool safeWrite(IStream*, char);
bool safeWrite(IStream*, short);
bool safeWrite(IStream*, int);
bool safeWrite(IStream*, float);
bool safeWrite(IStream*, double);
bool safeWrite(IStream*, unsigned char);
bool safeWrite(IStream*, unsigned short);
bool safeWrite(IStream*, unsigned int);
bool safeWrite(IStream*, long long);
bool safeWrite(IStream*, unsigned long long);
bool safeRead(IStream*, bool&);
bool safeRead(IStream*, char&);
bool safeRead(IStream*, short&);
bool safeRead(IStream*, int&);
bool safeRead(IStream*, float&);
bool safeRead(IStream*, double&);
bool safeRead(IStream*, unsigned char&);
bool safeRead(IStream*, unsigned short&);
bool safeRead(IStream*, unsigned int&);
bool safeRead(IStream*, long long&);
bool safeRead(IStream*, unsigned long long&);

// Strings carry a signed 32-bit character count, followed by native character bytes.
// Reads reject lengths outside [0, 1000000) / [0, 500000); a short payload leaves
// the resized destination and any bytes already transferred intact.
bool safeWrite(IStream*, const std::string&);
bool safeRead(IStream*, std::string&);
bool safeWrite(IStream*, const std::wstring&);
bool safeRead(IStream*, std::wstring&);
bool safeWrite(IStream*, const std::ostringstream&);

// Transfers the requested bytes once, including a zero-byte request.
bool safeWrite(IStream*, const void*, unsigned int);
bool safeRead(IStream*, void*, unsigned int);
} } }
#endif
