// [TEMP] [CHOSEN, not recovered] Content-free template, traversal, scheduling and digest checks.
#include "AI/AIInterface/BFKnowledge/AITemplateManager.h"
#include "AI/AIInterface/BFKnowledge/AITemplatePlugInManager.h"
#include "AI/AIInterface/BFKnowledge/WeaponTemplateManager.h"
#include "Core/MD5String.h"
#include "Core/TrueRandom.h"
#include "retail_record_checks.h"
#include "IO/Console/Console.h"
#include "Scene/Object/BinTreeCuller.h"
#include "Scene/Object/FrequencyManager.h"
#include "Scene/Object/ObjectPredicator.h"
#include "Scene/Object/QuadTreeCuller.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>

namespace dice { namespace hfe { namespace world {
// [TEMP] Exercises the unused iterative overload and inert stream helpers without a game object.
struct CullerTraversalFixture
{
    static void collect(BinTreeCuller& culler, std::vector<IObject*>& out, int depth)
    {
        culler.m_queryOut = &out;
        culler.m_traversalChild[depth] = 7;
        culler.getAllObjects(culler.m_root, depth);
    }
    static bool finalAscent(const BinTreeCuller& culler, int depth)
    {
        return culler.m_traversalChild[depth] == 8;
    }
    static bool inertStreams(BinTreeCuller& culler)
    {
        int index = 19;
        culler.saveObject(nullptr, nullptr);
        culler.saveTree(nullptr, nullptr, index);
        std::vector<IObject*> objects(1, nullptr);
        std::vector<BinTreeCuller::Node*> nodes(1, nullptr);
        culler.loadTree(nullptr, nullptr, &objects, &nodes);
        return culler.loadObject(nullptr, nullptr) == 0 && index == 19 &&
            objects.size() == 1 && nodes.size() == 1;
    }
};
} } }

namespace {
int checks = 0, failures = 0;
void check(bool condition, const char* name)
{
    ++checks;
    if (!condition) { ++failures; std::printf("FAIL %s\n", name); }
}



// [TEMP] Supplies a defining filename to the production create methods.
struct WorkingConsole : dice::hfe::io::OldConsole
{
    std::string file;
    const std::string& getWorkingFile() const override { return file; }
};

template<class Manager, class Template>
void checkManager(const Manager& manager, std::vector<Template*> objects)
{
    std::list<Template*> used(1, nullptr);
    manager.getAllUsedTemplates(used);
    std::sort(objects.begin(), objects.end(), std::less<Template*>());
    const std::vector<Template*> expected{nullptr, objects[0], objects[1], objects[2]};
    check(std::vector<Template*>(used.begin(), used.end()) == expected,
          "used templates append in pointer order and exclude unrecorded templates");
    manager.getAllUsedTemplates(used);
    check(used.size() == 7, "enumeration retains existing output and does not deduplicate it");
    std::list<std::string> files{"z.con", "kept"};
    manager.getAllUsedTemplateFiles(files);
    check(files == std::list<std::string>({"z.con", "kept", "a.con", "z.con"}),
          "file enumeration sorts and deduplicates only its own additions");
}

void checkTemplates()
{
    using namespace dice::hfe;
    WorkingConsole console;
    io::OldConsole* const previous = io::mainConsole;
    io::mainConsole = &console;
    {
        ai::AITemplateManager manager;
        std::list<std::string> empty{"kept"};
        manager.getAllUsedTemplateFiles(empty);
        check(empty == std::list<std::string>({"kept"}), "empty AI manager retains output");
        console.file = "z.con";
        manager.create("a");
        ai::AITemplate* first = manager.getActiveTemplate();
        console.file = "a.con";
        manager.create("b");
        ai::AITemplate* second = manager.getActiveTemplate();
        manager.create("c");
        ai::AITemplate* third = manager.getActiveTemplate();
        console.file.clear();
        manager.create("d");
        checkManager(manager, std::vector<ai::AITemplate*>{first, second, third});
        check(manager.getWorkingFileAndPath(first) == "z.con" &&
              manager.getWorkingFileAndPath(second) == "a.con", "AI defining file lookup");
    }
    {
        ai::AITemplatePlugInManager manager;
        console.file = "z.con";
        manager.create("Physical", "a");
        ai::AITemplatePlugIn* first = manager.getActiveTemplatePlugIn();
        console.file = "a.con";
        manager.create("Physical", "b");
        ai::AITemplatePlugIn* second = manager.getActiveTemplatePlugIn();
        manager.create("Physical", "c");
        ai::AITemplatePlugIn* third = manager.getActiveTemplatePlugIn();
        console.file.clear();
        manager.create("Physical", "d");
        checkManager(manager, std::vector<ai::AITemplatePlugIn*>{first, second, third});
        check(manager.getWorkingFileAndPath(first) == "z.con" &&
              manager.getWorkingFileAndPath(second) == "a.con", "plug-in defining file lookup");
    }
    {
        ai::WeaponTemplateManager manager(6);
        console.file = "z.con";
        manager.create("a");
        ai::WeaponTemplate* first = manager.getActiveTemplate();
        console.file = "a.con";
        manager.create("b");
        ai::WeaponTemplate* second = manager.getActiveTemplate();
        manager.create("c");
        ai::WeaponTemplate* third = manager.getActiveTemplate();
        console.file.clear();
        manager.create("d");
        checkManager(manager, std::vector<ai::WeaponTemplate*>{first, second, third});
        check(manager.getWorkingFileAndPath(first) == "z.con" &&
              manager.getWorkingFileAndPath(second) == "a.con", "weapon defining file lookup");
        manager.reset();
        std::list<ai::WeaponTemplate*> used;
        manager.getAllUsedTemplates(used);
        check(used.empty(), "weapon reset clears recorded-file enumeration");
    }
    io::mainConsole = previous;
}

// [TEMP] Counts predicate calls and rejects every object without dereferencing it.
struct RejectObjects : dice::hfe::world::ObjectPredicator
{
    int calls = 0;
    bool predicate(dice::hfe::world::IObject*) override { ++calls; return false; }
    unsigned int getFlags() const override { return 0; }
    bool performCulling(dice::hfe::world::IObject*) override { return true; }
};

void checkCullers()
{
    using namespace dice::hfe;
    using namespace world;
    BinTreeCuller culler;
    std::vector<IObject*> out;
    CullerTraversalFixture::collect(culler, out, 0);
    check(out.empty() && CullerTraversalFixture::finalAscent(culler, 0),
          "null iterative root still increments the preceding state word");
    // [TEMP] Borrowed identity tokens; neither the culler nor predicator reads an IObject.
    int tokens[3];
    IObject* a = reinterpret_cast<IObject*>(&tokens[0]);
    IObject* b = reinterpret_cast<IObject*>(&tokens[1]);
    IObject* c = reinterpret_cast<IObject*>(&tokens[2]);
    culler.createObject(Vec3{0, 1, 0}, 1, a);
    culler.createObject(Vec3{2, 1, 0}, 1, b);
    culler.createObject(Vec3{4, 1, 0}, 1, c);
    culler.getAllObjects(out);
    const std::vector<IObject*> order = out;
    check(order.size() == 3, "recursive collector sees all leaves");
    RejectObjects predicate;
    out.clear();
    culler.getObjects(Vec3{0, 1, 0}, 100, out, &predicate);
    check(out.empty() && predicate.calls == 3, "sphere query dispatches the predicator");
    culler.getAllObjects(out);
    check(out.empty() && predicate.calls == 6, "recursive collector retains previous filter");
    CullerTraversalFixture::collect(culler, out, 1);
    check(out == order && predicate.calls == 6 && CullerTraversalFixture::finalAscent(culler, 1),
          "iterative collector preserves leaf order while ignoring the predicator");
    CullerTraversalFixture::collect(culler, out, 0);
    check(out.size() == 6 && std::equal(order.begin(), order.end(), out.begin() + 3) &&
          CullerTraversalFixture::finalAscent(culler, 0), "iterative depth zero appends safely");
    check(CullerTraversalFixture::inertStreams(culler), "dedicated stream helpers do no work");
    check(culler.save("") == 1 && culler.load("") == 1,
          "dedicated persistence acknowledges even an empty path");
    QuadTreeCuller quad;
    quad.getAllObjects(out);
    check(out.size() == 6, "quad-tree full collection leaves output untouched");
}

void checkFrequency()
{
    dice::hfe::world::FrequencyManager manager;
    std::vector<std::vector<float> > ticks;
    manager.getUpdateList(1.0f / 64, ticks);
    check(ticks.size() == 256 && ticks[0].size() == 10 && ticks[1].size() == 1 &&
          ticks[2].size() == 2 && ticks[128].size() == 8, "default ten-band tick distribution");
    const std::vector<float> expected{1.0f/16384, 1.0f/8192, 1.0f/4096, 1.0f/2048,
        1.0f/1024, 1.0f/512, 1.0f/256, 1.0f/128, 1.0f/64, 1.0f/64};
    check(ticks[0] == expected && ticks[255][0] == 1.0f/16384,
          "elapsed times accumulate backwards and append highest frequency first");
    ticks[0].insert(ticks[0].begin(), 42);
    ticks.resize(300);
    manager.getUpdateList(1.0f / 64, ticks);
    check(ticks.size() == 256 && ticks[0].size() == 21 && ticks[0][0] == 42 &&
          ticks[1].size() == 2, "resize shrinks outer list and retains existing inner values");
    ticks.clear();
    manager.setBaseFrequency(240);
    manager.getUpdateList(1.0f / 64, ticks);
    check(ticks.size() == 1024 && ticks[0].size() == 10 && ticks[0][0] == 1.0f/65536 &&
          ticks[0][8] == 1.0f/256 && ticks[0][9] == 1.0f/64,
          "higher base frequency doubles counts while retaining the base-band update");
    ticks.clear();
    manager.getUpdateList(0, ticks);
    check(ticks.size() == 256 && ticks[0] == std::vector<float>(10, 0),
          "zero frame time keeps the minimum powers of two and emits zero deltas");
}

void checkRandom()
{
    using namespace dice::hfe;
    const float initial = TrueRandom::random();
    check(initial >= 0 && initial <= 1, "first draw initializes the C-library random source");
    TrueRandom::init();
    std::srand(19);
    const int first = std::rand(), second = std::rand();
    std::srand(19);
    check(TrueRandom::random() == static_cast<float>(first) / 2147483648.0f &&
          std::rand() == second, "initialized random uses one C-library draw and ELF scale");
    std::srand(19);
    check(!TrueRandom::doIt(0.00001f) && !TrueRandom::doIt(-1) && std::rand() == first,
          "threshold refusals consume no random draws");
    std::srand(19);
    check(!TrueRandom::doIt(std::numeric_limits<float>::quiet_NaN()) && std::rand() == second,
          "unordered probability consumes one draw and rejects");
    check(TrueRandom::doIt(2), "probabilities above one still sample and accept");
    std::srand(19);
    const float sample = TrueRandom::random();
    std::srand(19);
    check(TrueRandom::between(10, -10) == 10 + static_cast<int>(-20 * sample),
          "integer reversed endpoints truncate the negative scaled difference");
    std::srand(19);
    check(TrueRandom::between(10.0f, -10.0f) == 10 - 20 * sample,
          "float reversed endpoints retain interpolation direction");
    std::srand(19);
    unsigned char guard = 73;
    check(TrueRandom::random(nullptr, 0) && TrueRandom::random(&guard, -1) &&
          guard == 73 && std::rand() == first, "nonpositive byte counts succeed without draws");
    std::srand(19);
    unsigned char bytes[3] = {0, 0, 77};
    const unsigned char expectedA = static_cast<unsigned char>(255 * TrueRandom::random());
    const unsigned char expectedB = static_cast<unsigned char>(255 * TrueRandom::random());
    std::srand(19);
    check(TrueRandom::random(bytes, 2) && bytes[0] == expectedA && bytes[1] == expectedB &&
          bytes[2] == 77, "byte fill makes one between(0,255) draw per byte");
}

void checkDigest()
{
    using dice::hfe::MD5String;
    // ELF 0x083C4F49..71 initializes these words; 0x083C5240..5BEA implements
    // the standard rounds/LE codecs that produce these digest bytes.
    const char* texts[] = {"", "abc", "1234567890123456789012345678901234567890"
        "1234567890123456789012345678901234567890"};
    const unsigned char expected[][16] = {
        {0xd4,0x1d,0x8c,0xd9,0x8f,0x00,0xb2,0x04,0xe9,0x80,0x09,0x98,0xec,0xf8,0x42,0x7e},
        {0x90,0x01,0x50,0x98,0x3c,0xd2,0x4f,0xb0,0xd6,0x96,0x3f,0x7d,0x28,0xe1,0x7f,0x72},
        {0x57,0xed,0xf4,0xa2,0x2b,0xe3,0xc9,0x55,0xac,0x49,0xda,0x2e,0x21,0x07,0xb6,0x7a}
    };
    for (int i = 0; i < 3; ++i)
    {
        MD5String value(texts[i]);
        check(std::memcmp(&value, expected[i], 16) == 0, "RFC MD5 text digest");
    }
    MD5String zero, a, b;
    const unsigned char empty[16] = {};
    check(std::memcmp(&zero, empty, 16) == 0, "default digest is zero rather than MD5(empty)");
    // [TEMP] Seed the complete byte-only object representation for unsigned comparison cases.
    unsigned char* aBytes = reinterpret_cast<unsigned char*>(&a);
    unsigned char* bBytes = reinterpret_cast<unsigned char*>(&b);
    aBytes[0] = 255;
    bBytes[1] = 128;
    check(a < b && a > b && a <= b && a >= b && !(a == b),
          "crossing unsigned bytes make both shipped order comparisons true");
    check(zero == zero && !(zero < zero) && !(zero > zero) && zero <= zero && zero >= zero,
          "equal digests retain inclusive comparisons");
    check(&(b = a) == &b && b == a && &(b = b) == &b && b == a,
          "assignment copies every byte, returns receiver and tolerates self assignment");
    const char embedded[] = {'a','b','c',0,'d',0};
    MD5String truncated(embedded), abc("abc");
    check(truncated == abc, "text hashing stops at the first null byte");

    using namespace dice::hfe;
    MD5_CTX context = {{0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476}, {0, 0}, {0}};
    // ELF 0x083C5294..0x083C5323: partial input and subsequent full blocks share one state.
    const unsigned char* input = reinterpret_cast<const unsigned char*>(texts[2]);
    MD5Update(&context, input, 17);
    MD5Update(&context, input + 17, 63);
    unsigned char digest[16];
    MD5Final(digest, &context);
    check(std::memcmp(digest, expected[2], 16) == 0, "split input retains the block remainder");
    // ELF 0x083C535B/538A/539F/53B7: original 640-bit length, padded to 1024 bits;
    // the digest/state/count remain after Final (epilogue at 0x083C53BC).
    unsigned char state[16];
    MD5Encode(state, context.state, 16);
    check(context.count[0] == 1024 && context.count[1] == 0 &&
          std::memcmp(state, expected[2], 16) == 0, "final retains padded count and digest state");
    // ELF 0x083C5B50..70 / 0x083C5BB0..D8: LE byte order, unsigned high byte.
    unsigned int words[] = {0x89abcdef, 0x01234567};
    const unsigned char littleEndian[] = {0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01};
    unsigned char encoded[8];
    MD5Encode(encoded, words, 8);
    unsigned int decoded[2];
    MD5Decode(decoded, littleEndian, 8);
    check(std::memcmp(encoded, littleEndian, 8) == 0 && decoded[0] == words[0] && decoded[1] == words[1],
          "engine MD5 codecs use little-endian unsigned words");
    // ELF 0x083C525B..80: low count wraps, carry increments high, then length>>29 is added.
    context.count[0] = 0xfffffff8;
    context.count[1] = 7;
    MD5Update(&context, input, 1);
    check(context.count[0] == 0 && context.count[1] == 8, "bit count carries into the high word");
}
}

int main()
{
    checkRetailRecordChecks(check);
    checkTemplates();
    checkCullers();
    checkFrequency();
    checkRandom();
    checkDigest();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
