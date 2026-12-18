// [TEMP] [CHOSEN, not recovered] Registry/query observers; no geometry instance or device is created.
// Production source: Game/Objects/Projectiles/GenericProjectileTemplate.cpp
#include "client_ui_fixture.h"
#include "../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../BF2/Geom/GeometryTemplateManager.h"
#include "../BF2/Geom/MeshTemplate.h"
#include "../BF2/Core/Ids.h"
namespace dice { namespace hfe { namespace geom {
IBase* __fastcall createGeometryTemplateManager(unsigned int, IBase*);
} } }
struct Face : IBase {
    int releases = 0;
    void addRef() override { std::abort(); }
    int getRef() override { std::abort(); }
    int release() override { return ++releases; }
    void* queryInterface(unsigned int) const override { std::abort(); }
};
struct Geometry : dice::hfe::geom::MeshTemplate {
    mutable int queries = 0;
    Face* face = nullptr;
    void* queryInterface(unsigned int iid) const override {
        CHECK(iid == geom::IID_IGeometry);
        ++queries;
        return face;
    }
};
extern "C" int bf2ClientCheckMain(int, char**)
{
    world::GenericProjectileTemplate projectile;
    Geometry geometry;
    Face face;
    g_geometryTemplateManager = nullptr;
    projectile.setGeometry("absent-manager");
    CHECK(projectile.getGeometry() == "absent-manager" && geometry.queries == 0);
    auto* manager = static_cast<geom::IGeometryTemplateManager*>(
        geom::createGeometryTemplateManager(geom::IID_IGeometryTemplateManager, nullptr));
    CHECK(manager != nullptr);
    g_geometryTemplateManager = manager;
    projectile.setGeometry("absent-template");
    CHECK(projectile.getGeometry() == "absent-template" && geometry.queries == 0);
    manager->registerTemplate(&geometry, "fixture");
    projectile.setGeometry("fixture");
    CHECK(projectile.getGeometry() == "fixture" && geometry.queries == 1 && face.releases == 0);
    geometry.face = &face;
    projectile.setGeometry("FiXtUrE");
    CHECK(projectile.getGeometry() == "FiXtUrE" && geometry.queries == 2 && face.releases == 1);
    // Repeated assignment still queries; the borrowed template itself is never released here.
    const int refs = geometry.getRef();
    projectile.setGeometry(projectile.getGeometry());
    CHECK(geometry.queries == 3 && face.releases == 2 && geometry.getRef() == refs);
    return finish();
}
