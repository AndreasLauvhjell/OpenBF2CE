// [TEMP] [CHOSEN, not recovered] Explicit-instantiation access exemption.
#pragma once
namespace retail_seam { namespace access {
template<class Tag, typename Tag::Type Member> struct Expose {
    friend typename Tag::Type member(Tag) { return Member; }
};
} }
#define RETAIL_MEMBER(Tag, Class, MemberType, Name) \
    struct Tag { using Type = MemberType Class::*; friend Type member(Tag); }; \
    template struct retail_seam::access::Expose<Tag, &Class::Name>;
