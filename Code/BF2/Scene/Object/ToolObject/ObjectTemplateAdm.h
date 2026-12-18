// Administrator shared by editor commands and dedicated-server level scripts.
// The file-scope instance creates static objects and spawners through Object.create.
// The layer array starts with visible main; persistence uses the owned memory stream.
// Header name [INFERRED]; source path is attested. Unimplemented operations remain [FRONTIER].

#ifndef SCENE_OBJECT_TOOLOBJECT_OBJECTTEMPLATEADM_H     // [INFERRED] guard style
#define SCENE_OBJECT_TOOLOBJECT_OBJECTTEMPLATEADM_H

#include <string>
#include <vector>

#include "../../../Core/Ids.h"
#include "../../../Core/SmartItf.h"
#include "../../../Math/Vec3.h"
#include "../../../Math/Mat4.h"

namespace dice {
namespace hfe {

namespace world { class IObject; class IObjectTemplate; }
namespace io { class IMemStream; class IStream; class File; }
template <typename T> class StringHash;

namespace tool {

extern const char* const DefaultLayer;               // _ZN4dice3hfe4tool12DefaultLayerE -> "main"

class ObjectTemplateAdm
{
public:
    struct Layer
    {
        std::string name;                            // ELF +0x00
        bool        hidden;                          // ELF +0x04; layer stride 0x08
    };

    ObjectTemplateAdm();
    ~ObjectTemplateAdm();

    // Creation - the `Object.create` family (all three read end to end)
    // if template && (setActiveObjectTemplate(template), getActiveObjectTemplate())
    //   obj = getActiveObjectTemplate()->createObject(); if obj: setAbsolutePosition(pos);
    //   m = parent ? relative : absolute transformation; setRotationZXY(m, -rot.z, -rot.y, -rot.x)
    //   (yaw/pitch/roll, negated - BF2's .con rotation convention); write it back the same way;
    //   updateFlags(0x20000, 0); init(). Then activateObject(obj, false) and return obj - or, for
    //   a null / unregistered template, activateObject(0, false) and 0.
    world::IObject* createObject(const world::IObjectTemplate* objectTemplate, const Vec3& position,
                                 const Vec3& rotation);
    world::IObject* createObject(const world::IObjectTemplate* objectTemplate, const Vec3& position);   // rotation 0
    world::IObject* createObject(const world::IObjectTemplate* objectTemplate);                         // both 0

    // an object without a template is refused (false); `toggle` && it is already
    // the active object -> deactivate (setActiveObject(0)); else make it the active object and make
    // its template the active template. Returns true.
    bool activateObject(world::IObject* object, bool toggle);
    bool setActiveObject(world::IObject* object);    // activateObject(object, false)

    // Selects and returns the active template. The class-name overload performs class
    // lookups but does not compare their results before selecting it.
    world::IObjectTemplate* setActiveObjectTemplate(const world::IObjectTemplate* objectTemplate);
    void setActiveObjectTemplate(const std::string& className, const world::IObjectTemplate* objectTemplate);

    // "" -> the active object, else the name hash.
    world::IObject* getObjectFromName(const std::string& name);
    // "" -> the active template, else the name lookup.
    const world::IObjectTemplate* getTemplateFromName(const std::string& name);

    // Sends start/stop/forced start/forced stop messages to a non-null object.
    // Ordinary messages respect effect masks; forced messages bypass them.
    // TemplateMessage enumerator names remain [UNRESOLVED].
    void start(world::IObject* object);
    void stop(world::IObject* object);
    void forceStart(world::IObject* object);
    void forceStop(world::IObject* object);

    // Console text producers behind ObjectTemplate.type/printScript/listObjectsOfTemplate and
    // Object.listObjectsOfTemplate. getTemplateType is the registered class name alone;
    // getObjectTemplateInfo prefixes the quoted template name and appends " of primitive <class>";
    // getObjectInfo is one `<name> with ID <id> of template <info>` row; listObjectsOfTemplate joins
    // the rows of every grid object whose template pointer matches, each followed by a newline.
    std::string getTemplateType(const world::IObjectTemplate* objectTemplate);
    std::string getObjectTemplateInfo(const world::IObjectTemplate* objectTemplate);
    std::string getObjectInfo(const world::IObject* object);
    std::string listObjectsOfTemplate(const world::IObjectTemplate* objectTemplate);

    // Serialises an object/template to console script through the tool script writer (the
    // IConsoleSaveable arm of the supplied IBase). Both write into the admin's owned memory
    // stream (m_memStream), which initMemStream creates once and clears on every reuse.
    std::string printObjectCreationScript(world::IObject* object);
    std::string printTemplateCreationScript(const world::IObjectTemplate* objectTemplate);

    // Object.delete / ObjectTemplate.delete. deleteObject removes the object and clears the active
    // cursor when it named the removed object; deleteTemplate first destroys every object of the
    // template, then removes the template and clears the active cursor when it named it.
    void deleteObject(world::IObject* object);
    void deleteTemplate(const world::IObjectTemplate* objectTemplate);

    std::string listMeshes();
    std::string listTextures();
    std::string listObjects();
    std::string listTemplates(const std::string& prefix);
    void deleteAllTemplates();
    void deleteAllObjects();

    bool saveTemplate(const world::IObjectTemplate*, const std::string&);
    bool saveAllUsedTemplates(const std::string&) const;
    bool saveVehicleTemplate(const world::IObjectTemplate*, const std::string&);
    bool saveTemporaryVehicleTemplate(const world::IObjectTemplate*, const std::string&);
    void saveTemplateHierarchy(io::IStream*, const world::IObjectTemplate*, StringHash<std::string>&);
    int getTemplateCategory(const world::IObjectTemplate*);
    void saveTemplateHierarchy2(io::IStream*, io::IStream*, io::IStream*,
                               const world::IObjectTemplate*, StringHash<std::string>&);
    void saveVehiclesTemplateHierarchy(io::IStream*, const world::IObjectTemplate*, StringHash<std::string>&);
    bool saveTemplateToFile(const std::string& templateName, const std::string&);
    bool saveAllSpawnTemplates(const std::string&, bool spawnPoints, bool objectSpawners, bool controlPoints);
    std::string listAllVehicles();
    // Dedicated-server bodies return the supplied position without changing terrain or objects.
    Vec3 setObjectToGround(world::IObject*);
    Vec3 getGroundPos(const Vec3&);
    bool saveAllTemplates(const std::string&);
    bool saveAllObjects(const std::string&, bool spawnPoints, bool objectSpawners, bool controlPoints);
    bool saveAllSpawners();
    void saveSpawners(bool spawnPoints, bool objectSpawners, bool controlPoints);
    bool saveAllTemplatesAndObjects(const std::string& objects, const std::string& templates);
    bool loadAllObjects(const std::string& file, const std::string& path);
    bool loadAllTemplates(const std::string& file, const std::string& path);
    bool loadAllTemplatesAndObjects(const std::string&, const std::string&,
                                   const std::string&, const std::string&);
    void updateTemplate(const world::IObjectTemplate*);
    void updateAllTemplates();
    Mat4 getMoveObjectToCameraMatrix(world::IObject*);

    void deleteAllLayers();
    int getLayerId(const std::string& name);
    bool getLayerName(int id, std::string& name);
    void setActiveLayer(const std::string& name);
    void setActiveLayerId(int id);
    std::string listLayers();
    void createNewLayer(const std::string& name);
    void removeLayer(const std::string& name);
    // Replaces the layer named by the second argument with the first argument.
    void renameLayer(const std::string& name, const std::string& existing);
    void hideLayer(const std::string& name);
    void showLayer(const std::string& name);
    void activateNextLayer();
    bool isLayerHidden(int id);

    void quickReloadTemplate(const world::IObjectTemplate*);
    void quickReloadActiveTemplate(const world::IObjectTemplate*);
    bool setShowEntryPoints(bool);
    void saveAllEffects();
    int restoreFolderFromArchive(const std::string&);
    void saveTreeStructure(io::IStream*, const world::IObjectTemplate*, int depth);
    int saveTemplateTreeStructure(const std::string& templateName, const std::string& file);
    int saveFolderToArchive(const std::string&, bool, bool);
    int addArchiveFiles(const std::string&, std::vector<std::string>&, bool);

    static std::string mActiveLayer;
    static int mActiveLayerId;
    static std::string mDefaultSaveObjectFile;
    static std::string mDefaultSaveObjectTemplateFile;

private:
    friend struct ObjectTemplateAdmConsoleAccess;
    // Lazily creates m_memStream (through the CID_MemStream factory) or clears the existing one.
    void initMemStream();

    unsigned char m_flag0;                           // +0x000
    unsigned char m_flag1;                           // +0x001
    Layer         m_layers[128];                     // ELF +0x004..+0x403
    SmartItf<io::IMemStream, &io::IID_IMemStream> m_memStream; // ELF +0x404; sizeof 0x408
};

// The file-scope instance ModuleToolObject.cpp's console executors address directly (0x8AB0B40 -
// no symbol survives; the name is [CHOSEN]).
extern ObjectTemplateAdm objectTemplateAdm;

} // namespace tool
} // namespace hfe
} // namespace dice

#endif // SCENE_OBJECT_TOOLOBJECT_OBJECTTEMPLATEADM_H
