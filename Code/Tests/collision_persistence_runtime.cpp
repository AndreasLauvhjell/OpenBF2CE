// [TEMP] [CHOSEN, not recovered] Synthetic streams, sound observers and geometry only.
// Include the production TUs to select their private query/configuration cells without a test API.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <vector>
#define private public
#include "Physics/CollisionManager.h"
#include "../BF2/Physics/Bsp.h"
#undef private
#include "../BF2/Physics/CollisionManager.cpp"
#include "../BF2/Physics/CollisionMeshTemplate.cpp"
#include "../BF2/Physics/Bsp.cpp"
#include "Physics/MMCell.h"
#include "Sound/BfSound.h"
#include "Sound/SoundObjectTemplate.h"

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int failures, checks;
void check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::fprintf(stderr, "FAIL %s\n", message); }
}
bool same(const Vec3& a, const Vec3& b)
{
    return std::fabs(a.x-b.x)<0.00002f && std::fabs(a.y-b.y)<0.00002f && std::fabs(a.z-b.z)<0.00002f;
}

struct Bytes : io::INonlinearStream
{
    std::vector<unsigned char> bytes;
    std::vector<unsigned int> writes;
    unsigned int cursor = 0;
    int releases = 0;
    bool failWrites = false;
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return ++releases; }
    void* queryInterface(unsigned int) const override { return nullptr; }
    unsigned int read(void* output, unsigned int size) override
    {
        if (cursor + size > bytes.size()) std::abort();
        if (size) std::memcpy(output, bytes.data()+cursor, size);
        cursor += size;
        return size;
    }
    unsigned int write(const void* input, unsigned int size) override
    {
        writes.push_back(size);
        if (failWrites) return 0;
        if (size)
        {
            const unsigned char* data = static_cast<const unsigned char*>(input);
            bytes.insert(bytes.end(), data, data+size);
        }
        return size;
    }
    int skip(unsigned int size) override { return cursor += size; }
    int getAvailableBytes() override { return bytes.size()-cursor; }
    io::IStream* clone() override { std::abort(); }
    bool canRead() override { return true; }
    bool canWrite() override { return true; }
    int seek(io::SeekOrigin origin, int offset) override
    {
        if (origin != io::SEEKORIGIN_BEGIN || offset < 0) std::abort();
        return cursor = static_cast<unsigned int>(offset);
    }
    int getPosition() override { return cursor; }
    int getSize() override { return bytes.size(); }
    template<class T> void append(const T& value) { write(&value, sizeof(value)); }
    unsigned int word(unsigned int offset) const
    {
        unsigned int result; std::memcpy(&result, bytes.data()+offset, 4); return result;
    }
};

CollisionLod* triangle(CollisionMeshTemplate& mesh)
{
    mesh.m_lods.resize(1);
    CollisionGeom& geometry = mesh.m_lods[0];
    for (int& remap : geometry.colRemap) remap = 0;
    CollisionLod* data = new CollisionLod;
    geometry.lods.push_back(data);
    data->vertices = {{-2,0,0},{2,0,0},{0,0,2}};
    data->faces.push_back(CollisionFace{0,1,2,7});
    data->materials = {7,8,9};
    data->boundingBox.m_min = {-2,0,0}; data->boundingBox.m_max = {2,0,2};
    mesh.m_loaded = 1;
    return data;
}

void persistence()
{
    // ELF 0x0838D050 / 0x08394C50: no V8 owner, empty pools, populated pools, short writes.
    Bytes stream;
    Bsp empty;
    check(!empty.save(&stream) && stream.writes.empty(), "legacy wrapper refuses save without writes");
    BspV8 tree;
    check(tree.save(&stream), "empty V8 save");
    check(stream.writes == std::vector<unsigned int>({12,12,4,0,4,0})
          && stream.bytes.size()==32 && stream.word(24)==0 && stream.word(28)==0,
          "empty V8 preserves zero-sized write calls");
    stream = Bytes(); stream.failWrites = true;
    check(tree.save(&stream) && stream.writes.size()==6, "V8 ignores failed writes");

    // ELF 0x083A1380: unloaded refusal, raw records, ASCII flag, prebuilt tree reuse.
    CollisionMeshTemplate mesh;
    stream = Bytes();
    check(!mesh.save(&stream) && stream.writes.empty(), "unloaded mesh save refuses before writes");
    CollisionLod* data = triangle(mesh);
    check(mesh.save(&stream) && data->bsp.bspV8, "mesh save builds missing V8 tree");
    const std::vector<unsigned int> prefix = {4,4,4,8,4,36,6,24,1};
    check(stream.writes.size()==15 && std::equal(prefix.begin(),prefix.end(),stream.writes.begin()),
          "mesh save writes raw face vertex material bounds and flag boundaries");
    check(stream.word(0)==1 && stream.word(4)==1 && stream.word(8)==1 && stream.word(20)==3
          && stream.bytes[90]=='1', "mesh save counts and ASCII BSP flag");
    check(std::memcmp(stream.bytes.data()+12,data->faces.data(),8)==0
          && std::memcmp(stream.bytes.data()+24,data->vertices.data(),36)==0
          && std::memcmp(stream.bytes.data()+60,data->materials.data(),6)==0
          && std::memcmp(stream.bytes.data()+66,&data->boundingBox,24)==0,
          "mesh save byte payload widths and order");
    Bytes v8;
    check(data->bsp.save(&v8) && std::equal(v8.bytes.begin(),v8.bytes.end(),stream.bytes.begin()+91),
          "mesh wrapper forwards V8 serialization");
    BspV8 loaded;
    check(loaded.load(&v8,&data->vertices,&data->faces), "serialized V8 reload");
    Bytes again;
    check(loaded.save(&again) && again.bytes==v8.bytes, "V8 byte roundtrip");
    const std::vector<unsigned char> firstSave = stream.bytes;
    stream = Bytes();
    check(mesh.save(&stream) && stream.bytes==firstSave, "repeated save reuses built tree");
    stream = Bytes(); stream.failWrites = true;
    check(mesh.save(&stream) && stream.writes.size()==15, "mesh ignores failed writes");
}

void legacyQueries()
{
    // ELF 0x0838EFC0 / 0x0838F320: the original leaves use shared context and stamps.
    std::vector<const BspNode::Face*> output;
    Vec3 origin = {-3,0,0}, end = {-2,0,0};
    s_legacyResult = &output; s_legacyP0 = &origin; s_legacyP1 = &end;
    s_legacyDir = {1,0,0}; s_legacyRadius = 1; s_legacyStamp = 101;
    BspNode::Face front = {}, back = {}, tangent = {};
    front.normal = {-1,0,0}; back.normal = {1,0,0}; tangent.normal = {0,1,0};
    BspNode::Face* references[] = {&front,&back,&tangent,&front};
    BspNode leaf; leaf.faceCount = 4; leaf.faces = references;
    check(leaf.getCollidingFacesInsideSphere() && output.size()==1 && output[0]==&front,
          "sphere leaf facing filter and duplicate stamp");
    check(back.lastQueryStamp==101 && tangent.lastQueryStamp==101,
          "sphere stamps rejected faces");
    check(leaf.getCollidingFacesInsideSphere() && output.size()==1, "sphere stamped leaf still reports true");
    ++s_legacyStamp; output.clear();
    check(leaf.getAllFaces(false) && output.size()==1 && output[0]==&front,
          "getAllFaces leaf ignores frontFaces argument");
    ++s_legacyStamp; output.clear(); tangent.normal.x=std::numeric_limits<float>::quiet_NaN();
    check(leaf.getAllFaces(true) && output==std::vector<const BspNode::Face*>({&front,&tangent}),
          "getAllFaces unordered facing dot is accepted");
    ++s_legacyStamp; output.clear();
    check(leaf.getCollidingFacesInsideSphere() && output==std::vector<const BspNode::Face*>({&front,&tangent}),
          "sphere unordered facing dot is accepted");
    ++s_legacyStamp; output.clear();
    check(leaf.getCollidingFacesInsideCapsule() && output==std::vector<const BspNode::Face*>({&front,&tangent}),
          "0838F2C9 capsule unordered facing dot is accepted");
    // ELF 0838F2A4..0838F2C9 and 0838F0C4..0838F0ED: live dot is -2^-46,
    // although rounding either product to binary32 would make it zero.
    s_legacyDir={1+0x1p-23f,1,0};
    front.normal={1-0x1p-23f,-1,0}; tangent.normal={0,0,0};
    ++s_legacyStamp; output.clear();
    check(leaf.getCollidingFacesInsideCapsule() && output==std::vector<const BspNode::Face*>({&front}),
          "0838F2C9 live capsule facing dot");
    ++s_legacyStamp; output.clear();
    check(leaf.getCollidingFacesInsideSphere() && output==std::vector<const BspNode::Face*>({&front}),
          "0838F0ED live sphere facing dot");
    ++s_legacyStamp; output.clear();
    check(leaf.getAllFaces(false) && output==std::vector<const BspNode::Face*>({&front}),
          "0838F3C9 live all-face dot retains negative cancellation residual");
    s_legacyDir={1,0,0};

    // ELF 0838DF5B..0838DF92 classifies all three live vertex dots before allocating.
    {
        const std::vector<Vec3> vertices(3,Vec3{1+0x1p-23f,1,0});
        Bsp builder;
        builder.m_buildVertices=&vertices; builder.m_totalFaceRefs=1;
        BspNode::Face face{}; face.v0=0; face.v1=1; face.v2=2;
        builder.bspNode.planeNormal={1-0x1p-23f,-1,0};
        builder.bspNode.faceCount=1;
        builder.bspNode.faces=new BspNode::Face*[1]{&face};
        builder.bspNode.createChildNodesFromSplitPlane(builder);
        check(builder.bspNode.childNode1 && !builder.bspNode.childNode2 &&
              builder.bspNode.faceCount==0 && builder.m_totalFaceRefs==1,
              "0838DF92 live face sides select only the negative child");
    }

    BspNode root, left, right;
    BspNode::Face a = {}, b = {};
    a.normal = b.normal = {-1,0,0};
    BspNode::Face* pa = &a; BspNode::Face* pb = &b;
    left.faceCount=right.faceCount=1; left.faces=&pa; right.faces=&pb;
    root.planeNormal={1,0,0}; root.childNode1=&left; root.childNode2=&right;
    auto sphere = [&]() { ++s_legacyStamp; output.clear(); return root.getCollidingFacesInsideSphere(); };
    check(sphere() && output==std::vector<const BspNode::Face*>({&a}), "sphere negative-side child");
    origin.x=3;
    check(sphere() && output==std::vector<const BspNode::Face*>({&b}), "sphere positive-side child");
    origin.x=1;
    check(sphere() && output==std::vector<const BspNode::Face*>({&a,&b}), "sphere touching plane visits left then right");
    origin.x=std::numeric_limits<float>::quiet_NaN();
    check(sphere() && output==std::vector<const BspNode::Face*>({&b}), "sphere unordered plane distance selects right child");
    // ELF 0838E940..0838E980: both unordered segment endpoints select child 2.
    end.x=origin.x;
    ++s_legacyStamp; output.clear();
    check(root.getCollidingFaces(true) && output==std::vector<const BspNode::Face*>({&b}),
          "segment unordered endpoints select right child");
    end.x=-2;
    origin.x=3; root.childNode2=nullptr;
    check(!sphere() && output.empty(), "sphere missing selected child");
    origin.x=0;
    check(sphere() && output.size()==1, "sphere overlap with only left child");
    root.childNode1=nullptr; root.childNode2=&right;
    check(sphere() && output.size()==1, "sphere overlap with only right child");
    root.childNode2=nullptr;
    check(!sphere(), "sphere empty internal node");

    // Calling getCollidingFaces instead of getAllFaces on children makes false accept +X faces.
    a.normal=b.normal={1,0,0}; root.childNode1=&left; root.childNode2=&right;
    ++s_legacyStamp; output.clear();
    check(root.getAllFaces(false) && output==std::vector<const BspNode::Face*>({&a,&b}),
          "getAllFaces internal nodes dispatch segment walker in child order");
    root.childNode1=root.childNode2=nullptr;
    check(!root.getAllFaces(true), "getAllFaces empty internal node");
    s_legacyResult=nullptr; s_legacyP0=s_legacyP1=nullptr;
}

void versionEightQueries()
{
    BspV8 tree;
    tree.m_queryCounter=1;
    tree.m_faces.resize(2); tree.m_faceIndices={0,1};
    BspV8::Node node{};
    node.flags=4u|8u|(1u<<16)|(1u<<24); node.child[0]=0; node.child[1]=1;
    std::vector<const BspNode::Face*> output;
    BspV8::SearchContext context{};
    context.result=&output; context.collectAll=1; context.noFacingFilter=true;
    context.origin={std::numeric_limits<float>::quiet_NaN(),0,0}; context.radius=1;
    // ELF 083958F4..083958F8 rejects only an ordered greater comparison.
    tree.getSphereCollidingFaces(node,&context);
    check(output.size()==2 && output[0]==&tree.m_faces[0] && output[1]==&tree.m_faces[1],
          "V8 unordered sphere plane visits both leaves in order");
    output.clear(); ++tree.m_queryCounter;
    context.origin={0,0,0}; context.dir={1,0,0}; context.radius=0;
    context.epsilon=std::numeric_limits<float>::quiet_NaN();
    // ELF 08395580 selects zero for the unordered lower window; 0839559B
    // does not reject the unordered upper window. Near leaf is child one.
    tree.getCollidingFaces(node,0,1,&context);
    check(output.size()==1 && output[0]==&tree.m_faces[1],"V8 unordered segment window still visits near leaf");
    output.clear(); ++tree.m_queryCounter;
    context.noFacingFilter=false; context.backFaces=false;
    context.dir={1.0f+std::ldexp(1.0f,-23),1,0};
    tree.m_faces[0].normal={1.0f-std::ldexp(1.0f,-23),-1,0};
    // ELF 08395A2A..08395A54 keeps (1+2^-23)*(1-2^-23)-1 = -2^-46.
    tree.copyCollidingFaces(&context,0,1);
    check(output.size()==1 && output[0]==&tree.m_faces[0],"V8 facing filter retains live dot sign");
}

struct Renderer : geom::IDebugRenderer
{
    std::vector<Mat4> spheres;
    std::vector<char>* order;
    explicit Renderer(std::vector<char>& calls) : order(&calls) {}
    void addRef() override {}
    int getRef() override { return 1; }
    int release() override { return 1; }
    void* queryInterface(unsigned int) const override { return nullptr; }
    void flush() override { std::abort(); }
    void queueGeometry(unsigned int cid,const Mat4& matrix,const std::string& technique) override
    { check(cid==81010 && technique.empty(), "capsule debug sphere class and technique"); spheres.push_back(matrix); order->push_back('S'); }
    void* acquireGeometry(unsigned int) override { std::abort(); }
    void clear() override { std::abort(); }
    IBase* createGraph() override { std::abort(); }
    void* destroy(unsigned int) override { std::abort(); }
    void queueFrustum(const Frustum&,unsigned int,unsigned char) override { std::abort(); }
};
struct Manager : CollisionManager
{
    std::vector<char>* order;
    std::vector<Vec3> starts, ends;
    explicit Manager(std::vector<char>& calls) : order(&calls) {}
    void drawLine(const Vec3& a,const Vec3& b,unsigned int colour) override
    { check(colour==0xffff, "capsule debug normal colour"); starts.push_back(a); ends.push_back(b); order->push_back('L'); }
};
void capsules(Manager& manager, ClassManager& registry, std::vector<char>& order)
{
    // ELF 0x083A3E90..0x083A40E8; BF2.exe 0x705A10..0x705B6D.
    Renderer renderer(order);
    IBase* managerBase=&manager; IBase* rendererBase=&renderer;
    registry.registerSingleton(SingletonRegInfo{"CollisionManager",&managerBase,0,0,4});
    registry.registerSingleton(SingletonRegInfo{"DebugRenderer",&rendererBase,0,0,4});
    CollisionMeshTemplate mesh; CollisionLod* data=triangle(mesh);
    check(data->bsp.build(&data->vertices,&data->faces,0), "capsule synthetic tree build");
    Mat4 transform=Mat4::getIdentity(); transform.m[12]=10; transform.m[13]=20; transform.m[14]=30;
    const Mat4 rotation=Mat4::getIdentity();
    std::vector<Vec3> normals(1,Vec3{7,8,9}), positions(1,Vec3{4,5,6});
    std::vector<float> distances(1,123);
    s_debugDrawQueries=true;
    const bool hit=mesh.getDistanceToCapsules(0,0,transform,rotation,Vec3{10,21,30},Vec3{0,-2,0},0.5f,
                                             normals,positions,distances);
    check(hit && distances.size()>1, "capsule edge collision appends contact");
    // ELF 083AD540..083AD5DE averages the two crossings onto the edge;
    // 083AD33C..083AD389 reports the zero separation minus the radius.
    check(distances.size()==2 && distances[1]==-0.5f && same(normals[1],Vec3{0,0,0}) &&
        same(positions[1],Vec3{10,20,30}),"083AD540 capsule midpoint contact and negative radius depth");
    check(same(normals[0],Vec3{7,8,9}) && same(positions[0],Vec3{4,5,6}) && distances[0]==123,
          "capsule query leaves earlier contacts unchanged");
    check(renderer.spheres.size()==distances.size()-1 && manager.starts.size()==renderer.spheres.size(),
          "capsule debug queues exactly one sphere and normal per new contact");
    for (unsigned int i=0;i<renderer.spheres.size();++i)
    {
        const Mat4& matrix=renderer.spheres[i];
        check(order[2*i]=='S' && order[2*i+1]=='L', "capsule debug sphere precedes line");
        for (int j=0;j<16;++j)
        {
            const float expected=j==0||j==5||j==10 ? 0.1f : (j==15 ? 1.0f :
                (j>=12&&j<=14 ? (&positions[i+1].x)[j-12] : 0.0f));
            check(matrix.m[j]==expected, "capsule debug sphere transform");
        }
        check(same(manager.starts[i],positions[i+1]) && same(manager.ends[i],
              Vec3{positions[i+1].x+normals[i+1].x,positions[i+1].y+normals[i+1].y,positions[i+1].z+normals[i+1].z}),
              "capsule debug normal uses transformed contact");
    }
    s_debugDrawQueries=false;
    registry.unregisterSingleton("DebugRenderer"); registry.unregisterSingleton("CollisionManager");
}

void spheres()
{
    CollisionMeshTemplate mesh; CollisionLod* data=triangle(mesh);
    // ELF 083A1BB0..083A1C10: floor applies only to requested LOD four;
    // the comparison is strict and unordered does not select the floor.
    data->maxBoundingRadius=0;
    check(mesh.getBoundingRadius(0,4)==.3f && mesh.getBoundingRadius(0,0)==0,"LOD four radius floor");
    data->maxBoundingRadius=.01f;
    check(mesh.getBoundingRadius(0,4)==.01f,"radius floor boundary");
    // ELF 083A16E2..083A16FD: clamp the mapped slot before the radius read.
    mesh.m_lods[0].colRemap[4]=-1;
    check(mesh.getBoundingRadius(0,4)==.01f,"missing radius layer clamps to first LOD");
    mesh.m_lods[0].colRemap[4]=99;
    check(mesh.getBoundingRadius(0,4)==.01f,"high radius layer clamps to last LOD");
    mesh.m_lods[0].colRemap[4]=0;
    data->maxBoundingRadius=std::numeric_limits<float>::quiet_NaN();
    check(std::isnan(mesh.getBoundingRadius(0,4)),"radius floor unordered input");
    // ELF 083A26D0..083A2857: stationary face pass appends depth twice;
    // 083A290E..083A2A0D transforms only the newly appended contact.
    check(data->bsp.build(&data->vertices,&data->faces,0),"sphere synthetic tree build");
    const Mat4 identity=Mat4::getIdentity();
    std::vector<Vec3> normals{{7,8,9}},positions{{4,5,6}};
    std::vector<float> first{91},second{92}; std::vector<int> materials{93};
    check(mesh.getDistanceToSphere(0,0,false,identity,identity,{0,.25f,1},{0,0,0},.5f,
        normals,positions,first,second,&materials),"stationary sphere face hit");
    check(first.size()==2 && second.size()==2 && normals.size()==2 && positions.size()==2 && materials.size()==2,
        "sphere appends one contact");
    if (first.size()==2 && second.size()==2 && normals.size()==2 && positions.size()==2 && materials.size()==2)
        check(first[1]==-.25f && second[1]==-.25f && same(normals[1],{0,1,0}) &&
            same(positions[1],{0,0,1}) && materials[1]==7,"083A2747 stationary contact values");
    check(same(normals[0],{7,8,9}) && same(positions[0],{4,5,6}) && first[0]==91 && second[0]==92 &&
        materials[0]==93,"sphere preserves earlier contacts");
}

struct Files : io::FileManager
{
    Bytes input, output;
    std::vector<std::string> paths;
    std::vector<int> modes, accesses;
    io::IStream* open(const std::string& path,io::FileMode mode,io::FileAccess access,unsigned int flags) override
    {
        check(flags==0, "conversion open flags"); paths.push_back(path); modes.push_back(mode); accesses.push_back(access);
        return access==2 ? &output : &input;
    }
};
void conversion(Manager& manager)
{
    // ELF 0x083990E2..0x083992F9: original path, 0/8/parts header, all parts, release.
    Files files; io::FileManager* previous=io::fileManager; io::fileManager=&files;
    const bool previousRead=s_keepAINavRead; s_keepAINavRead=true;
    s_collisionConfigValue=1; s_collisionNewSuffixValue=0;
    for (unsigned int minor : {7u,8u})
    {
        files.input=Bytes(); files.output=Bytes(); files.paths.clear(); files.modes.clear(); files.accesses.clear();
        files.input.append(0u); files.input.append(minor); files.input.append(2u);
        files.input.append(1u); files.input.append(0u); // one empty geometry, no LODs
        files.input.append(1u); files.input.append(0u);
        CollisionMeshTemplate first; first.m_name="synthetic"; first.m_directory="Meshes/";
        std::vector<CollisionMeshTemplate*> parts={&first};
        manager.load(parts);
        check(files.input.releases==1 && parts.size()==2, "conversion releases input and retains loaded parts");
        if (minor==7)
        {
            check(files.paths==std::vector<std::string>({"Meshes/synthetic.collisionMesh","mods/bf2/Meshes/synthetic.collisionMesh.new"})
                  && files.modes==std::vector<int>({2,0}) && files.accesses==std::vector<int>({0,2}),
                  "conversion output path and open modes");
            check(files.output.bytes.size()==20 && files.output.word(0)==0 && files.output.word(4)==8
                  && files.output.word(8)==2 && files.output.word(12)==0 && files.output.word(16)==0
                  && files.output.releases==1, "conversion V8 header and both part bodies");
        }
        else check(files.paths.size()==1 && files.output.writes.empty(), "V8 input skips conversion");
        delete parts[1];
    }
    s_collisionConfigValue=0; s_keepAINavRead=previousRead; io::fileManager=previous;
}

struct Sound : NullSound
{
    int releases=0;
    int release() override { return ++releases; }
};
struct Audio : BfSoundNull
{
    Sound sound;
    int creates=0;
    ISoundTemplate* received=nullptr;
    ISound* createSound(ISoundTemplate* value,IObject* owner) override
    { check(owner==nullptr, "material sound has no owner"); ++creates; received=value; return &sound; }
};
struct SoundTemplate : SoundObjectTemplate
{
    int uses=0;
    mutable int reads=0;
    void setIsUsed() override { ++uses; }
    ISoundTemplate* impl() const override { ++reads; return m_impl; }
};
void sounds()
{
    // ELF 0x0810E1D0 / 0x0810E360: only insertion marks used; replacement drops cached sound.
    Audio audio; IBfSound* previous=g_bfSound; g_bfSound=&audio;
    {
        SoundTemplate a,b;
        {
            MMCell cell;
            cell.setSoundTemplate(9,nullptr);
            check(cell.getSound(9,false)==nullptr && audio.creates==0, "null sound binding adds no entry");
            cell.setSoundTemplate(0,&a);
            check(a.uses==1 && audio.creates==0, "sound insertion marks used without creating instance");
            check(cell.getSound(8,false)==nullptr, "missing indexed sound without fallback");
            check(cell.getSound(8,true)==&audio.sound && audio.creates==1 && a.reads==1 && audio.received==a.m_impl,
                  "sound fallback forwards engine template and creates lazily");
            check(cell.getSound(0,false)==&audio.sound && audio.creates==1, "cached sound reused");
            cell.setSoundTemplate(0,&b);
            check(b.uses==0 && audio.sound.releases==1, "replacement releases cached sound without used hook");
            check(cell.getSound(0,false)==&audio.sound && audio.creates==2 && b.reads==1, "replacement recreates lazily");
            cell.setSoundTemplate(0,nullptr);
            check(audio.sound.releases==1 && cell.getSound(0,false)==nullptr, "null binding keeps cached sound but hides direct lookup");
            check(cell.getSound(2,true)==&audio.sound && audio.creates==2, "fallback returns retained instance with null template");
        }
        check(audio.sound.releases==2, "cell destruction releases retained instance");
    }
    g_bfSound=previous;
}
}

int main()
{
    persistence(); legacyQueries(); versionEightQueries(); sounds();
    {
        // ELF 083A1CC4..083A1FD0: direct caller output to the BSP, then
        // copied normal, rotation, translation and optional material publication.
        CollisionMeshTemplate mesh;
        CollisionLod* data=triangle(mesh);
        Mat4 transform=Mat4::getIdentity();
        transform.m[12]=10; transform.m[13]=20; transform.m[14]=30;
        const Mat4 inverse=Mat4::getIdentity();
        Vec3 normal{7,8,9},position{4,5,6};
        float plane=91,along=93; int material=-1;
        check(!mesh.getDistance(0,0,true,transform,inverse,{10,22,31},{0,-4,0},
            normal,position,plane,along,&material,nullptr,true,false) &&
            same(normal,{7,8,9}) && same(position,{4,5,6}) && material==-1,
            "083A1CCD missing tree refuses without output publication");
        check(data->bsp.build(&data->vertices,&data->faces,0),"ray synthetic tree build");
        check(mesh.getDistance(0,0,true,transform,inverse,{10,22,31},{0,-4,0},
            normal,position,plane,along,&material,nullptr,true,false) &&
            same(normal,{0,1,0}) && same(position,{10,20,31}) && material==7,
            "083A1E77..083A1F80 ray output rotation and translation");
        Vec3 aliased{};
        check(mesh.getDistance(0,0,true,transform,inverse,{10,22,31},{0,-4,0},
            aliased,aliased,plane,along,nullptr,nullptr,true,false) && same(aliased,{10,21,30}),
            "083A1EAC..083A1F80 aliased normal overwrites the BSP point before position rotation");
    }
    {
        // ELF 083A6853..083A68AD: min preserves unordered; max takes the candidate.
        CollisionMeshTemplate mesh;
        CollisionLod* first=triangle(mesh);
        CollisionLod* second=new CollisionLod;
        mesh.m_lods[0].lods.push_back(second); mesh.m_lods[0].colRemap[1]=1;
        const float nan=std::numeric_limits<float>::quiet_NaN();
        first->boundingBox.m_min={nan,0,0}; first->boundingBox.m_max={nan,1,1};
        second->boundingBox.m_min={-2,-2,-2}; second->boundingBox.m_max={2,2,nan};
        Vec3 low{},high{};
        check(mesh.getBoundingBoxMinMax(low,high) && std::isnan(low.x) && low.y==-2 &&
            high.x==2 && std::isnan(high.z),"083A688E unordered max selection");
    }
    {
        // ELF 083953EF..0839551C: owned face pool, orientation and degenerate normal.
        std::vector<Vec3> vertices{{0,0,0},{1,0,0},{1,1,0}};
        std::vector<CollisionFace> faces{{0,1,2,7},{0,0,0,9}};
        BspV8 tree;
        tree.m_vertices=&vertices; tree.copyFaces(&faces);
        check(tree.m_faces.size()==2 && same(tree.m_faces[0].normal,{0,0,-1}) &&
            same(tree.m_faces[1].normal,{0,0,0}) && tree.m_faces[0].material==7 &&
            tree.m_faces[0].lastQueryStamp==0,"08395310 copied face normals and metadata");
    }
    {
        // ELF 083A0DEC..083A0DF3 stops after layer 1. A vertical face's
        // normal Y is zero, so all three edge pairs pass the original threshold.
        CollisionMeshTemplate mesh;
        CollisionLod* first=triangle(mesh);
        first->vertices={{0,0,0},{0,2,0},{0,0,2}};
        CollisionLod* second=new CollisionLod;
        second->vertices=first->vertices; second->faces=first->faces;
        mesh.m_lods[0].lods.push_back(second); mesh.m_lods[0].colRemap[2]=1;
        mesh.buildEdgeInfo();
        check(first->edgeIndices==std::vector<unsigned short>({0,1,1,2,2,0}) && second->edgeIndices.empty(),
              "wall edge pairs visit only collision layer one");
    }
    EventManager events; EventManager* previousEvents=eventManager; eventManager=&events;
    ClassManager registry; ClassManager* previousRegistry=classManager; classManager=&registry;
    {
        std::vector<char> order;
        Manager manager(order);
        capsules(manager,registry,order); spheres(); conversion(manager);
    }
    classManager=previousRegistry; eventManager=previousEvents;
    std::printf("collision persistence checks: %d checks, %d failures\n",checks,failures);
    return failures ? 1 : 0;
}
