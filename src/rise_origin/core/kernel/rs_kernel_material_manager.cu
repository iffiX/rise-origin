// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Muhan Li (iffi/iffiX)

#include <algorithm>

#include "rise_origin/core/kernel/rs_kernel_manager.h"
#include "rise_origin/device/algorithm/rs_copy.h"
#include "rise_origin/logic/utils/rs_material_pair_c.h"
#include "rise_origin/logic/vision/rs_vision_material_m.h"
#include "rs_kernel_material_manager.h"
#include "rs_kernel_texture_manager.h"

using namespace std;
using namespace rise::rsc;
using namespace rise::logic;
using namespace rise::device;

namespace rise {

/*****************************************************************
 * RS_KernelMaterialManager
 *****************************************************************/
RS_KernelMaterialManager::RS_KernelMaterialManager() { _createLutTables(); }

void RS_KernelMaterialManager::init(
    RS_KernelManager* kernel_manager,
    float default_u_static,
    float default_u_dynamic,
    float default_restitution
) {
    _kernel_manager = kernel_manager;
    _default_u_static = default_u_static;
    _default_u_dynamic = default_u_dynamic;
    _default_restitution = default_restitution;
    _current_table_dim = 0;
    _kernel_manager->enterKernelDataCriticalZone();
    _initKernelTablesData();
    _kernel_manager->exitKernelDataCriticalZone();
}

void RS_KernelMaterialManager::free() {
    if (_kernel_manager == nullptr) return;

    _kernel_manager->enterKernelDataCriticalZone();
    _freeKernelTablesData();
    _kernel_manager->exitKernelDataCriticalZone();

    // Vision-slot texture references release with the slots.
    _materials.clear();
    _material_registrations.clear();
    _material_use_count.clear();
    _unary_property_name_to_loc.clear();
    _pair_property_name_to_loc.clear();
    _material_unary_properties.clear();
    _material_is_emissive_at_init.clear();
    _material_pair_properties.clear();
    _vision_slots.clear();
    _dirty_vision_materials.clear();
    _is_tables_dirty = false;
    _pending_table_dim = 0;
    _added_names.clear();
    _retired_materials.clear();
    _retired_unary_properties.clear();
    _retired_pair_properties.clear();
    _current_table_dim = 0;
    _kernel_manager = nullptr;
}

void RS_KernelMaterialManager::commit() {
    _added_names.clear();
    _retired_unary_properties.clear();
    _retired_pair_properties.clear();
    for (auto& retired : _retired_materials) _eraseMaterial(retired.first);
    _retired_materials.clear();

    if (!_is_tables_dirty && _dirty_vision_materials.empty()) return;
    _kernel_manager->enterKernelDataCriticalZone();

    if (_is_tables_dirty) {
        _resizeKernelTablesData(_pending_table_dim);
        for (RIndex wid : _reset_material_wids) _resetKernelTableRowData(wid);
        _reset_material_wids.clear();
        // Reapply every pair property over the resized tables.
        for (auto& [key, props_map] : _material_pair_properties) {
            // Note: Structured bindings cannot be captured by a lambda
            // before C++20, so bind to a plain variable first.
            const auto& pair_key = key;
            for (auto& [ti, prop_variant] : props_map) {
                prop_variant.visit([&](auto& p) {
                    using T = std::decay_t<decltype(p)>;
                    if constexpr (std::is_same_v<T, RSC_MaterialPairPropertyCoulombFriction>) {
                        _updateKernelCoulombFrictionData(pair_key.first, pair_key.second, p);
                    } else if constexpr (std::is_same_v<T, RSC_MaterialPairPropertyRestitution>) {
                        _updateKernelRestitutionData(pair_key.first, pair_key.second, p);
                    }
                });
            }
        }
        _is_tables_dirty = false;
    }

    for (RIndex wid : _dirty_vision_materials) {
        auto slot_it = _vision_slots.find(wid);
        if (slot_it == _vision_slots.end()) continue;
        const RSize uc = _material_use_count.count(wid) ? _material_use_count.at(wid) : 0;
        if (uc > 0) {
            _initKernelVisionSlotData(wid);
        } else {
            // A slot created by a reference that never reached a commit has no segment.
            if (slot_it->second.vision_material_base != RS_NULL_HANDLE) {
                _freeKernelVisionSlotData(wid);
            }
            _vision_slots.erase(wid);
        }
    }
    _dirty_vision_materials.clear();

    _kernel_manager->exitKernelDataCriticalZone();
}

void RS_KernelMaterialManager::rollback() {
    _reset_material_wids.clear();
    // Added names first, since a retired entry may share its name with one added after it. A
    // material's properties were added after it, so they are gone by the time it is reached.
    for (auto it = _added_names.rbegin(); it != _added_names.rend(); ++it) {
        const string& name = *it;
        if (auto m_it = _material_registrations.find(name); m_it != _material_registrations.end()) {
            _eraseMaterial(m_it->second.wid());
            _material_registrations.erase(m_it);
        } else if (_unary_property_name_to_loc.count(name) > 0) {
            _takeUnaryProperty(name);
        } else if (_pair_property_name_to_loc.count(name) > 0) {
            _takePairProperty(name);
        }
    }
    _added_names.clear();

    // Newest first, so a property lands back at the slot it left.
    for (auto it = _retired_unary_properties.rbegin(); it != _retired_unary_properties.rend();
         ++it) {
        auto& props_of_type = _material_unary_properties[it->material_wid][it->type];
        props_of_type.insert(
            props_of_type.begin() + RS_MIN(it->index, props_of_type.size()), it->property
        );
        string name;
        it->property.visit([&](auto& p) { name = p.name; });
        _unary_property_name_to_loc.emplace(name, std::make_pair(it->material_wid, it->type));
        _material_property_registrations.emplace(name, std::move(it->registration));
    }
    _retired_unary_properties.clear();

    for (auto it = _retired_pair_properties.rbegin(); it != _retired_pair_properties.rend(); ++it) {
        _material_pair_properties[it->key].emplace(it->type, it->property);
        string name;
        it->property.visit([&](auto& p) { name = p.name; });
        _pair_property_name_to_loc.emplace(name, std::make_pair(it->key, it->type));
        _material_property_registrations.emplace(name, std::move(it->registration));
        _is_tables_dirty = true;
    }
    _retired_pair_properties.clear();

    for (auto& [material_wid, retired] : _retired_materials) {
        _material_registrations.emplace(
            _materials.at(material_wid).name, std::move(retired.registration)
        );
        for (auto& [name, registration] : retired.property_registrations) {
            _material_property_registrations.emplace(name, std::move(registration));
        }
        _unary_property_name_to_loc.merge(retired.unary_property_locs);
        _pair_property_name_to_loc.merge(retired.pair_property_locs);
    }
    _retired_materials.clear();
}

void RS_KernelMaterialManager::addMaterial(const RSC_Material& material, RGid gid) {
    if (_material_registrations.count(material.name) > 0) {
        RS_THROW(RS_DuplicateException("Material name '{}' already in use", material.name));
    }

    RS_KernelIdRegistration registration(
        _kernel_manager, RSE_KERNEL_ID_ESSENCE, material.name, gid
    );
    const RIndex material_wid = registration.wid();
    if (material_wid >= RS_WORLD_RSC_MATERIAL_MAX_NUM) {
        RS_THROW(RS_OutOfBoundsException(
            "Material \"{}\" gid {} is over limit {}",
            material.name,
            material_wid,
            RS_WORLD_RSC_MATERIAL_MAX_NUM
        ));
    }
    _materials[material_wid] = material;
    _material_registrations.emplace(material.name, std::move(registration));
    _material_use_count[material_wid] = 0;

    // Tables grow to fit this gid at the next commit; the vision slot waits for the first
    // reference.
    _pending_table_dim = RS_MAX(_pending_table_dim, static_cast<RSize>(material_wid + 1));
    if (material_wid < _current_table_dim) _reset_material_wids.push_back(material_wid);
    _is_tables_dirty = true;
    _added_names.push_back(material.name);
}

RIndex RS_KernelMaterialManager::findMaterial(const string& name) const {
    auto it = _material_registrations.find(name);
    return it == _material_registrations.end() ? RS_NULL_INDEX : it->second.wid();
}

RHandle RS_KernelMaterialManager::findVisionMaterialHandle(
    const string& name,
    const string& material_optical_name
) const {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) return RS_NULL_HANDLE;
    const RIndex material_wid = it->second.wid();
    auto sit = _vision_slots.find(material_wid);
    if (sit == _vision_slots.end()) return RS_NULL_HANDLE;
    const RHandle base = sit->second.vision_material_base;
    if (base == RS_NULL_HANDLE || material_optical_name.empty()) return base;

    // Resolve the named optical property to its slot within this material's optical list. Only
    // this material's optical properties are searched, so no other material can be reached.
    auto pit = _material_unary_properties.find(material_wid);
    if (pit == _material_unary_properties.end()) return RS_NULL_HANDLE;
    auto oit =
        pit->second.find(std::type_index(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet)));
    if (oit == pit->second.end()) return RS_NULL_HANDLE;
    const auto& opticals = oit->second;
    for (RSize slot = 0; slot < opticals.size(); ++slot) {
        if (opticals[slot].as<RSC_MaterialOpticalPropertySimpleMicrofacet>().name ==
            material_optical_name) {
            return static_cast<RHandle>(base + slot);
        }
    }
    return RS_NULL_HANDLE;
}

void RS_KernelMaterialManager::removeMaterial(const string& name) {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) {
        RS_THROW(RS_NotFoundException("Material '{}' not found", name));
    }
    const RIndex material_wid = it->second.wid();

    if (auto uc_it = _material_use_count.find(material_wid);
        uc_it != _material_use_count.end() && uc_it->second > 0) {
        RS_THROW(RS_InvalidOperationException(
            "Material '{}' is still used by {} structure(s), so the supervisor and the kernel "
            "disagree",
            name,
            uc_it->second
        ));
    }

    RetiredMaterial retired;
    retired.registration = std::move(it->second);
    _material_registrations.erase(it);
    _takeMaterialProperties(material_wid, retired);

    // A material added since the last commit() has no device data, so it and its properties go
    // at once; their registrations deregister as retired goes out of scope.
    if (_retractAddedName(name)) {
        for (auto& property : retired.property_registrations) _retractAddedName(property.first);
        _eraseMaterial(material_wid);
        return;
    }

    // A slot only exists if the material was referenced then dereferenced; its device data is
    // freed by the next commit (use_count is 0).
    if (_vision_slots.count(material_wid) > 0) {
        _dirty_vision_materials.insert(material_wid);
    }
    _retired_materials.emplace(material_wid, std::move(retired));
}

void RS_KernelMaterialManager::referenceMaterial(const string& name) {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) {
        RS_THROW(RS_NotFoundException("Material '{}' not found", name));
    }
    const RIndex material_wid = it->second.wid();
    RSize& uc = _material_use_count[material_wid];
    uc += 1;
    if (uc == 1) {
        // First reference resolves the optical channels host side; the slot is committed later.
        _vision_slots.emplace(material_wid, MaterialVisionSlot{});
        _resolveVisionSlot(material_wid);
        _dirty_vision_materials.insert(material_wid);
    }
}

void RS_KernelMaterialManager::dereferenceMaterial(const string& name) {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) {
        RS_THROW(RS_NotFoundException("Material '{}' not found", name));
    }
    const RIndex material_wid = it->second.wid();
    auto uc_it = _material_use_count.find(material_wid);
    if (uc_it == _material_use_count.end() || uc_it->second == 0) {
        RS_LOG(
            _kernel_manager->getLogger(),
            error,
            "Material '{}' use_count underflow on dereference.",
            name
        );
        return;
    }
    uc_it->second -= 1;
    if (uc_it->second == 0 && _vision_slots.count(material_wid) > 0) {
        // Drop the texture references now so the texture commit sees the lower use_count; the
        // device slots are freed at the next commit.
        auto& slot = _vision_slots.at(material_wid);
        for (auto& optical : slot.opticals) {
            optical.albedo = MaterialVisionTextureReference{};
            optical.roughness_metalness = MaterialVisionTextureReference{};
            optical.emission = MaterialVisionTextureReference{};
        }
        _dirty_vision_materials.insert(material_wid);
    }
}

RSize RS_KernelMaterialManager::getMaterialUseCount(const string& name) const {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) {
        RS_THROW(RS_NotFoundException("Material '{}' not found", name));
    }
    auto uc_it = _material_use_count.find(it->second.wid());
    return uc_it == _material_use_count.end() ? 0 : uc_it->second;
}

void RS_KernelMaterialManager::addMaterialProperty(const UnaryPropertyVariant& property, RGid gid) {
    property.visit([&](auto& p) {
        using T = std::decay_t<decltype(p)>;
        const auto& prop_name = p.name;
        const auto& mat_ref = p.material_reference;

        auto mat_it = _material_registrations.find(mat_ref);
        if (mat_it == _material_registrations.end()) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Material property '{}' references unknown material '{}'", prop_name, mat_ref
            ));
        }
        const RIndex material_wid = mat_it->second.wid();

        // Reject property add when the material is already in use. A live vision slot holds one
        // device slot per optical property, so its optical count cannot change under placed voxels.
        const RSize uc =
            _material_use_count.count(material_wid) ? _material_use_count.at(material_wid) : 0;
        if (uc > 0) {
            RS_THROW(RS_InvalidOperationException(
                "Cannot add unary property '{}' on material '{}': material is already in use ({} "
                "reference(s))",
                prop_name,
                mat_ref,
                uc
            ));
        }

        if (_unary_property_name_to_loc.count(prop_name) > 0 ||
            _pair_property_name_to_loc.count(prop_name) > 0) {
            RS_THROW(
                RS_DuplicateException("Material property name '{}' already in use", prop_name)
            );
        }

        _material_property_registrations.emplace(
            prop_name,
            RS_KernelIdRegistration(_kernel_manager, RSE_KERNEL_ID_ESSENCE, prop_name, gid)
        );

        auto& props_map = _material_unary_properties[material_wid];
        const std::type_index ti{typeid(T)};
        auto type_it = props_map.find(ti);
        const bool has_type = type_it != props_map.end() && !type_it->second.empty();
        if constexpr (std::is_same_v<T, RSC_MaterialOpticalPropertySimpleMicrofacet>) {
            // Every optical property of a material must share one category, since face roles and
            // the emissive voxel set are classified per material, not per voxel.
            if (has_type) {
                const auto& first =
                    type_it->second.front().as<RSC_MaterialOpticalPropertySimpleMicrofacet>();
                const bool first_emissive = !first.emission_texture_reference.empty() &&
                                            first.emission_radiance > 0;
                const bool this_emissive = !p.emission_texture_reference.empty() &&
                                           p.emission_radiance > 0;
                if (first.is_transparent != p.is_transparent || first_emissive != this_emissive) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "Material optical property '{}' category differs from the first optical "
                        "property of material '{}'; all optical properties of a material must "
                        "share "
                        "one category (opaque, transparent or emissive)",
                        prop_name,
                        mat_ref
                    ));
                }
                if (type_it->second.size() >= RS_WORLD_RSC_MATERIAL_MAX_OPTICAL_PROPERTY_NUM) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "Material '{}' optical property '{}' is over per material limit {}",
                        mat_ref,
                        prop_name,
                        RS_WORLD_RSC_MATERIAL_MAX_OPTICAL_PROPERTY_NUM
                    ));
                }
            }
        } else if (has_type) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Material '{}' already has a property of type '{}'", mat_ref, ti.name()
            ));
        }
        props_map[ti].push_back(property);
        _unary_property_name_to_loc.emplace(prop_name, std::make_pair(material_wid, ti));

        if constexpr (std::is_same_v<T, RSC_MaterialOpticalPropertySimpleMicrofacet>) {
            // Validate texture references now (textures are registered before essences) so the
            // ctx mutation in referenceMaterial can only fail on OOM, never a missing texture.
            auto& tex_mgr = _kernel_manager->getKernelTextureManager();
            const std::string* tex_refs[] = {
                &p.albedo_texture_reference,
                &p.roughness_metalness_texture_reference,
                &p.emission_texture_reference
            };
            for (const std::string* tex_ref_ptr : tex_refs) {
                const std::string& tex_ref = *tex_ref_ptr;
                if (!tex_ref.empty() && !tex_mgr.hasTexture(tex_ref)) {
                    RS_THROW(RS_InvalidCharacterizationException(
                        "Material optical property '{}' references unknown texture '{}'",
                        prop_name,
                        tex_ref
                    ));
                }
            }
            // Re-resolve the vision slot if the material is currently referenced.
            if (_vision_slots.count(material_wid) > 0) {
                _resolveVisionSlot(material_wid);
                _dirty_vision_materials.insert(material_wid);
            }
        }
        _added_names.push_back(prop_name);
    });
}

void RS_KernelMaterialManager::addMaterialProperty(const PairPropertyVariant& property, RGid gid) {
    property.visit([&](auto& p) {
        using T = std::decay_t<decltype(p)>;
        const auto& prop_name = p.name;
        const auto& first_ref = p.first_material_reference;
        const auto& second_ref = p.second_material_reference;

        auto a_it = _material_registrations.find(first_ref);
        auto b_it = _material_registrations.find(second_ref);
        if (a_it == _material_registrations.end()) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Material pair property '{}' references unknown material '{}'", prop_name, first_ref
            ));
        }
        if (b_it == _material_registrations.end()) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Material pair property '{}' references unknown material '{}'",
                prop_name,
                second_ref
            ));
        }
        const RIndex a_wid = a_it->second.wid();
        const RIndex b_wid = b_it->second.wid();

        // Pair properties are physical; reject if either material is in use.
        const RSize uc_a = _material_use_count.count(a_wid) ? _material_use_count.at(a_wid) : 0;
        const RSize uc_b = _material_use_count.count(b_wid) ? _material_use_count.at(b_wid) : 0;
        if (uc_a > 0 || uc_b > 0) {
            RS_THROW(RS_InvalidOperationException(
                "Cannot add pair property '{}' on materials ('{}', '{}'): in use ({} / {} "
                "reference(s))",
                prop_name,
                first_ref,
                second_ref,
                uc_a,
                uc_b
            ));
        }

        if (_unary_property_name_to_loc.count(prop_name) > 0 ||
            _pair_property_name_to_loc.count(prop_name) > 0) {
            RS_THROW(
                RS_DuplicateException("Material property name '{}' already in use", prop_name)
            );
        }

        _material_property_registrations.emplace(
            prop_name,
            RS_KernelIdRegistration(_kernel_manager, RSE_KERNEL_ID_ESSENCE, prop_name, gid)
        );

        const PairKey key = makePairKey(a_wid, b_wid);
        auto& props_map = _material_pair_properties[key];
        const std::type_index ti{typeid(T)};
        if (props_map.find(ti) != props_map.end()) {
            RS_THROW(RS_InvalidCharacterizationException(
                "Material pair ('{}', '{}') already has a property of type '{}'",
                first_ref,
                second_ref,
                ti.name()
            ));
        }
        props_map.emplace(ti, property);
        _pair_property_name_to_loc.emplace(prop_name, std::make_pair(key, ti));

        // The table cell is written when the next commit() reassembles the tables.
        _is_tables_dirty = true;
        _added_names.push_back(prop_name);
    });
}

bool RS_KernelMaterialManager::hasMaterialProperty(const string& property_name) const {
    return _unary_property_name_to_loc.count(property_name) > 0 ||
           _pair_property_name_to_loc.count(property_name) > 0;
}

bool RS_KernelMaterialManager::isMaterialPropertyBelongTo(
    const string& material_name,
    const string& material_property_name
) const {
    auto loc_it = _unary_property_name_to_loc.find(material_property_name);
    if (loc_it == _unary_property_name_to_loc.end()) return false;
    auto mat_it = _material_registrations.find(material_name);
    if (mat_it == _material_registrations.end()) return false;
    return loc_it->second.first == mat_it->second.wid();
}

void RS_KernelMaterialManager::removeMaterialProperty(const string& property_name) {
    if (auto it = _unary_property_name_to_loc.find(property_name);
        it != _unary_property_name_to_loc.end()) {
        const RIndex material_wid = it->second.first;
        // Reject property remove when the parent material is in use.
        const RSize uc =
            _material_use_count.count(material_wid) ? _material_use_count.at(material_wid) : 0;
        if (uc > 0) {
            RS_THROW(RS_InvalidOperationException(
                "Cannot remove unary property '{}': parent material is in use ({} reference(s))",
                property_name,
                uc
            ));
        }
        RetiredUnaryProperty retired = _takeUnaryProperty(property_name);
        // A property added since the last commit() goes at once; its registration deregisters
        // as retired goes out of scope.
        if (_retractAddedName(property_name)) return;
        _retired_unary_properties.push_back(std::move(retired));
        return;
    }
    if (auto it = _pair_property_name_to_loc.find(property_name);
        it != _pair_property_name_to_loc.end()) {
        const PairKey key = it->second.first;
        // Pair properties are physical; reject if either material is in use.
        const RSize uc_a = _material_use_count.count(key.first) ? _material_use_count.at(key.first)
                                                                : 0;
        const RSize uc_b =
            _material_use_count.count(key.second) ? _material_use_count.at(key.second) : 0;
        if (uc_a > 0 || uc_b > 0) {
            RS_THROW(RS_InvalidOperationException(
                "Cannot remove pair property '{}': involved materials are in use ({} / {} "
                "reference(s))",
                property_name,
                uc_a,
                uc_b
            ));
        }
        RetiredPairProperty retired = _takePairProperty(property_name);
        if (_retractAddedName(property_name)) return;
        _retired_pair_properties.push_back(std::move(retired));
        // Device 2D-table cell stays until overwritten by a fresh pair property.
        return;
    }
    RS_THROW(RS_NotFoundException("Material property '{}' not found", property_name));
}

const rsc::RSC_Material* RS_KernelMaterialManager::getMaterialRSCByName(const string& name) const {
    auto it = _material_registrations.find(name);
    if (it == _material_registrations.end()) return nullptr;
    auto mit = _materials.find(it->second.wid());
    return mit == _materials.end() ? nullptr : &mit->second;
}

const RS_KernelMaterialManager::UnaryPropertyVariant*
RS_KernelMaterialManager::getMaterialUnaryPropertyRSCByName(const string& name) const {
    auto loc_it = _unary_property_name_to_loc.find(name);
    if (loc_it == _unary_property_name_to_loc.end()) return nullptr;
    auto pit = _material_unary_properties.find(loc_it->second.first);
    if (pit == _material_unary_properties.end()) return nullptr;
    auto tit = pit->second.find(loc_it->second.second);
    if (tit == pit->second.end()) return nullptr;
    for (const auto& property : tit->second) {
        bool is_match = false;
        property.visit([&](auto& p) { is_match = (p.name == name); });
        if (is_match) return &property;
    }
    return nullptr;
}

const RS_KernelMaterialManager::PairPropertyVariant*
RS_KernelMaterialManager::getMaterialPairPropertyRSCByName(const string& name) const {
    auto loc_it = _pair_property_name_to_loc.find(name);
    if (loc_it == _pair_property_name_to_loc.end()) return nullptr;
    auto pit = _material_pair_properties.find(loc_it->second.first);
    if (pit == _material_pair_properties.end()) return nullptr;
    auto tit = pit->second.find(loc_it->second.second);
    if (tit == pit->second.end()) return nullptr;
    return &tit->second;
}

vector<RSC_Material> RS_KernelMaterialManager::getMaterialRSCs() const {
    vector<RSC_Material> out;
    out.reserve(_materials.size());
    for (auto& kv : _materials) out.push_back(kv.second);
    return out;
}

vector<RS_KernelMaterialManager::UnaryPropertyVariant>
RS_KernelMaterialManager::getMaterialUnaryPropertyRSCs() const {
    vector<UnaryPropertyVariant> out;
    for (auto& [_, props_map] : _material_unary_properties) {
        for (auto& [__, props_of_type] : props_map) {
            for (auto& prop_variant : props_of_type) out.push_back(prop_variant);
        }
    }
    return out;
}

vector<RS_KernelMaterialManager::PairPropertyVariant>
RS_KernelMaterialManager::getMaterialPairPropertyRSCs() const {
    vector<PairPropertyVariant> out;
    for (auto& [_, props_map] : _material_pair_properties) {
        for (auto& [__, prop_variant] : props_map) out.push_back(prop_variant);
    }
    return out;
}

RS_Any RS_KernelMaterialManager::query(const string& material, const string& property) const {
    auto lut_it = _unary_lut.find(property);
    if (lut_it == _unary_lut.end()) {
        RS_LOG(_kernel_manager->getLogger(), error, "Unknown unary property '{}'.", property);
        return RS_NONE;
    }
    auto wid_it = _material_registrations.find(material);
    if (wid_it == _material_registrations.end()) return RS_NONE;
    auto props_it = _material_unary_properties.find(wid_it->second.wid());
    if (props_it == _material_unary_properties.end()) return RS_NONE;
    return lut_it->second.query_fn(props_it->second);
}

RS_Any RS_KernelMaterialManager::query(
    const string& first_material,
    const string& second_material,
    const string& property
) const {
    auto lut_it = _pair_lut.find(property);
    if (lut_it == _pair_lut.end()) {
        RS_LOG(_kernel_manager->getLogger(), error, "Unknown pair property '{}'.", property);
        return RS_NONE;
    }
    auto a_it = _material_registrations.find(first_material);
    auto b_it = _material_registrations.find(second_material);
    if (a_it == _material_registrations.end() || b_it == _material_registrations.end()) {
        return RS_NONE;
    }
    auto props_it =
        _material_pair_properties.find(makePairKey(a_it->second.wid(), b_it->second.wid()));
    if (props_it == _material_pair_properties.end()) return RS_NONE;
    return lut_it->second.query_fn(props_it->second);
}

bool RS_KernelMaterialManager::has(const string& material, const string& property) const {
    auto lut_it = _unary_lut.find(property);
    if (lut_it == _unary_lut.end()) {
        RS_LOG(_kernel_manager->getLogger(), error, "Unknown unary property '{}'.", property);
        return false;
    }
    auto wid_it = _material_registrations.find(material);
    if (wid_it == _material_registrations.end()) return false;
    auto props_it = _material_unary_properties.find(wid_it->second.wid());
    if (props_it == _material_unary_properties.end()) return false;
    return lut_it->second.has_fn(props_it->second);
}

bool RS_KernelMaterialManager::has(
    const string& first_material,
    const string& second_material,
    const string& property
) const {
    auto lut_it = _pair_lut.find(property);
    if (lut_it == _pair_lut.end()) {
        RS_LOG(_kernel_manager->getLogger(), error, "Unknown pair property '{}'.", property);
        return false;
    }
    auto a_it = _material_registrations.find(first_material);
    auto b_it = _material_registrations.find(second_material);
    if (a_it == _material_registrations.end() || b_it == _material_registrations.end())
        return false;
    auto props_it =
        _material_pair_properties.find(makePairKey(a_it->second.wid(), b_it->second.wid()));
    if (props_it == _material_pair_properties.end()) return false;
    return lut_it->second.has_fn(props_it->second);
}

void RS_KernelMaterialManager::_createLutTables() {
    _unary_lut = {
        {"density",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertyRigid)); it != m.end()) {
                  return it->second.front().as<RSC_MaterialPhysicalPropertyRigid>().density;
              }
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertySoft)); it != m.end()) {
                  return it->second.front().as<RSC_MaterialPhysicalPropertySoft>().density;
              }
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyRigid)) != m.end() ||
                     m.find(typeid(RSC_MaterialPhysicalPropertySoft)) != m.end();
          }}},
        {"fixed",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (m.find(typeid(RSC_MaterialPhysicalPropertyFixed)) != m.end()) return true;
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyFixed)) != m.end();
          }}},
        {"rigid",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (m.find(typeid(RSC_MaterialPhysicalPropertyRigid)) != m.end()) return true;
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyRigid)) != m.end();
          }}},
        {"atlas",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)) != m.end()) return true;
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)) != m.end();
          }}},
        {"soft",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertySoft)); it != m.end()) {
                  const auto& p = it->second.front().as<RSC_MaterialPhysicalPropertySoft>();
                  return std::make_tuple(
                      p.min_expansion,
                      p.max_expansion,
                      p.elastic_modulus,
                      p.fail_stress,
                      p.poissons_ratio
                  );
              }
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertySoft)) != m.end();
          }}},
        {"mass",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)); it != m.end()) {
                  return it->second.front().as<RSC_MaterialPhysicalPropertyAtlas>().mass;
              }
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)) != m.end();
          }}},
        {"com_position",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)); it != m.end()) {
                  return it->second.front().as<RSC_MaterialPhysicalPropertyAtlas>().com_position;
              }
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)) != m.end();
          }}},
        {"inertia",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)); it != m.end()) {
                  return it->second.front().as<RSC_MaterialPhysicalPropertyAtlas>().inertia;
              }
              return RS_NONE;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPhysicalPropertyAtlas)) != m.end();
          }}},
        {"is_transparent",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet));
                  it != m.end()) {
                  return it->second.front()
                      .as<RSC_MaterialOpticalPropertySimpleMicrofacet>()
                      .is_transparent;
              }
              return false;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet)) != m.end();
          }}},
        {"is_smooth_surface",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet));
                  it != m.end()) {
                  return it->second.front()
                      .as<RSC_MaterialOpticalPropertySimpleMicrofacet>()
                      .is_smooth_surface;
              }
              return false;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet)) != m.end();
          }}},
        {"is_emissive",
         {[](const UnaryPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet));
                  it != m.end()) {
                  const auto& p =
                      it->second.front().as<RSC_MaterialOpticalPropertySimpleMicrofacet>();
                  return !p.emission_texture_reference.empty() && p.emission_radiance > 0;
              }
              return false;
          },
          [](const UnaryPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet)) != m.end();
          }}},
    };

    _pair_lut = {
        {"coulomb_friction",
         {[](const PairPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPairPropertyCoulombFriction));
                  it != m.end()) {
                  const auto& p = it->second.as<RSC_MaterialPairPropertyCoulombFriction>();
                  return std::make_tuple(p.u_static, p.u_dynamic);
              }
              return RS_NONE;
          },
          [](const PairPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPairPropertyCoulombFriction)) != m.end();
          }}},
        {"restitution",
         {[](const PairPropertiesMap& m) -> RS_Any {
              if (auto it = m.find(typeid(RSC_MaterialPairPropertyRestitution)); it != m.end()) {
                  return it->second.as<RSC_MaterialPairPropertyRestitution>().restitution;
              }
              return RS_NONE;
          },
          [](const PairPropertiesMap& m) {
              return m.find(typeid(RSC_MaterialPairPropertyRestitution)) != m.end();
          }}},
    };
}

bool RS_KernelMaterialManager::_retractAddedName(const string& name) {
    auto it = std::find(_added_names.begin(), _added_names.end(), name);
    if (it == _added_names.end()) return false;
    _added_names.erase(it);
    return true;
}

void RS_KernelMaterialManager::_eraseMaterial(RIndex material_wid) {
    _material_unary_properties.erase(material_wid);
    for (auto p_it = _material_pair_properties.begin(); p_it != _material_pair_properties.end();) {
        if (p_it->first.first == material_wid || p_it->first.second == material_wid) {
            p_it = _material_pair_properties.erase(p_it);
        } else {
            ++p_it;
        }
    }
    _materials.erase(material_wid);
    _material_use_count.erase(material_wid);
    _material_is_emissive_at_init.erase(material_wid);
    // Device 2D-table cells of a removed wid stay until the wid is reissued; commit resets them.
}

void RS_KernelMaterialManager::_takeMaterialProperties(
    RIndex material_wid,
    RetiredMaterial& retired
) {
    for (auto p_it = _unary_property_name_to_loc.begin();
         p_it != _unary_property_name_to_loc.end();) {
        if (p_it->second.first == material_wid) {
            retired.property_registrations.emplace(
                p_it->first, std::move(_material_property_registrations.at(p_it->first))
            );
            _material_property_registrations.erase(p_it->first);
            retired.unary_property_locs.insert(*p_it);
            p_it = _unary_property_name_to_loc.erase(p_it);
        } else {
            ++p_it;
        }
    }
    for (auto p_it = _pair_property_name_to_loc.begin();
         p_it != _pair_property_name_to_loc.end();) {
        const auto& key = p_it->second.first;
        if (key.first == material_wid || key.second == material_wid) {
            retired.property_registrations.emplace(
                p_it->first, std::move(_material_property_registrations.at(p_it->first))
            );
            _material_property_registrations.erase(p_it->first);
            retired.pair_property_locs.insert(*p_it);
            p_it = _pair_property_name_to_loc.erase(p_it);
        } else {
            ++p_it;
        }
    }
}

RS_KernelMaterialManager::RetiredUnaryProperty RS_KernelMaterialManager::_takeUnaryProperty(
    const string& property_name
) {
    auto it = _unary_property_name_to_loc.find(property_name);
    RetiredUnaryProperty retired;
    retired.material_wid = it->second.first;
    retired.type = it->second.second;
    auto& props_map = _material_unary_properties.at(retired.material_wid);
    auto& props_of_type = props_map.at(retired.type);
    for (auto vit = props_of_type.begin(); vit != props_of_type.end(); ++vit) {
        bool is_match = false;
        vit->visit([&](auto& q) { is_match = (q.name == property_name); });
        if (is_match) {
            retired.index = static_cast<RSize>(vit - props_of_type.begin());
            retired.property = *vit;
            props_of_type.erase(vit);
            break;
        }
    }
    if (props_of_type.empty()) props_map.erase(retired.type);
    _unary_property_name_to_loc.erase(it);
    retired.registration = std::move(_material_property_registrations.at(property_name));
    _material_property_registrations.erase(property_name);
    return retired;
}

RS_KernelMaterialManager::RetiredPairProperty RS_KernelMaterialManager::_takePairProperty(
    const string& property_name
) {
    auto it = _pair_property_name_to_loc.find(property_name);
    RetiredPairProperty retired;
    retired.key = it->second.first;
    retired.type = it->second.second;
    auto& props_map = _material_pair_properties.at(retired.key);
    retired.property = props_map.at(retired.type);
    props_map.erase(retired.type);
    _pair_property_name_to_loc.erase(it);
    retired.registration = std::move(_material_property_registrations.at(property_name));
    _material_property_registrations.erase(property_name);
    return retired;
}

void RS_KernelMaterialManager::_resolveVisionSlot(RIndex material_wid) {
    auto slot_it = _vision_slots.find(material_wid);
    if (slot_it == _vision_slots.end()) return;
    auto& slot = slot_it->second;

    // The material's optical properties in registration order (may be absent).
    const std::vector<UnaryPropertyVariant>* opticals = nullptr;
    if (auto pit = _material_unary_properties.find(material_wid);
        pit != _material_unary_properties.end()) {
        if (auto oit = pit->second.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet));
            oit != pit->second.end() && !oit->second.empty()) {
            opticals = &oit->second;
        }
    }

    // Forbid post-init changes to emissive status. Structure managers cache their emissive voxel
    // set at structure init and would not observe a flip here. Optical properties of a material
    // share one category, so the first one carries the material's emissive status.
    const RSC_MaterialOpticalPropertySimpleMicrofacet* first =
        opticals != nullptr ? &opticals->front().as<RSC_MaterialOpticalPropertySimpleMicrofacet>()
                            : nullptr;
    const bool current_is_emissive = first != nullptr &&
                                     !first->emission_texture_reference.empty() &&
                                     first->emission_radiance > 0;
    auto init_it = _material_is_emissive_at_init.find(material_wid);
    if (init_it == _material_is_emissive_at_init.end()) {
        _material_is_emissive_at_init.emplace(material_wid, current_is_emissive);
    } else if (init_it->second != current_is_emissive) {
        RS_LOG(
            _kernel_manager->getLogger(),
            error,
            "Cannot change emissive status of material gid {} after first use.",
            material_wid
        );
        return;
    }

    // A material with no optical property still gets one default vision slot. Reassigning each
    // channel releases the previously-held texture reference.
    slot.optical_count = opticals != nullptr ? static_cast<RSize>(opticals->size()) : 1;
    slot.opticals.clear();
    slot.opticals.resize(slot.optical_count);
    for (RSize k = 0; k < slot.optical_count; ++k) {
        auto& out = slot.opticals[k];
        if (opticals == nullptr) {
            out.roughness_metalness = MaterialVisionTextureReference{
                RSE_VISION_SAMPLE_INPUT_CONSTANT, RColor3f(1.0f, 0.0f, 0.0f), {}
            };
            continue;
        }
        const auto& optical = (*opticals)[k].as<RSC_MaterialOpticalPropertySimpleMicrofacet>();
        out.albedo = _resolveVisionSampleInput(
            optical.albedo_texture_reference,
            RColor3f::zero(),
            RSE_TEXTURE_COLOR_SPACE_SRGB,
            RSE_TEXTURE_STORAGE_FORMAT_CONSTANT
        );
        out.roughness_metalness = _resolveVisionSampleInput(
            optical.roughness_metalness_texture_reference,
            RColor3f(1.0f, 0.0f, 0.0f),
            RSE_TEXTURE_COLOR_SPACE_LINEAR,
            RSE_TEXTURE_STORAGE_FORMAT_CONSTANT
        );
        out.emission = _resolveVisionSampleInput(
            optical.emission_texture_reference,
            RColor3f::zero(),
            RSE_TEXTURE_COLOR_SPACE_SRGB,
            RSE_TEXTURE_STORAGE_FORMAT_CONSTANT
        );
    }
}

RS_KernelMaterialManager::MaterialVisionTextureReference
RS_KernelMaterialManager::_resolveVisionSampleInput(
    const std::string& tex_ref,
    RColor3f default_constant,
    RSE_TextureColorSpace color_space,
    RSE_TextureStorageFormat storage_format
) {
    MaterialVisionTextureReference channel;
    if (tex_ref.empty()) {
        channel.input_type = RSE_VISION_SAMPLE_INPUT_CONSTANT;
        channel.constant_value = default_constant;
        return channel;
    }
    auto& tex_mgr = _kernel_manager->getKernelTextureManager();
    // Always reference (constants too) so texture removal stays guarded.
    channel.texture_reference =
        RS_KernelTextureReference(_kernel_manager, tex_ref, color_space, storage_format);
    if (tex_mgr.isConstant(tex_ref)) {
        channel.input_type = RSE_VISION_SAMPLE_INPUT_CONSTANT;
        channel.constant_value = tex_mgr.getConstant(tex_ref);
        return channel;
    }
    switch (tex_mgr.getTextureStorageFormat(tex_ref)) {
        case RSE_TEXTURE_STORAGE_FORMAT_GRID:
            channel.input_type = RSE_VISION_SAMPLE_INPUT_GRID;
            break;
        default:
            channel.input_type = RSE_VISION_SAMPLE_INPUT_CONSTANT;
            channel.constant_value = default_constant;
            break;
    }
    return channel;
}

void RS_KernelMaterialManager::_initKernelVisionSlotData(RIndex material_wid) {
    auto slot_it = _vision_slots.find(material_wid);
    if (slot_it == _vision_slots.end()) return;
    auto& slot = slot_it->second;

    // The material's optical properties in registration order (may be absent).
    const std::vector<UnaryPropertyVariant>* opticals = nullptr;
    if (auto pit = _material_unary_properties.find(material_wid);
        pit != _material_unary_properties.end()) {
        if (auto oit = pit->second.find(typeid(RSC_MaterialOpticalPropertySimpleMicrofacet));
            oit != pit->second.end() && !oit->second.empty()) {
            opticals = &oit->second;
        }
    }

    auto& tex_mgr = _kernel_manager->getKernelTextureManager();
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto& ctx = k_ptr->ctx;
        using ContextType = decltype(k_ptr->ctx);
        using FloatM = typename RS_VisionMaterialMem<ContextType::FloatMemAccuracy>::FloatM;

        // Allocate the material's device slots on first commit, one per optical property; the
        // pooled offset is stable afterwards.
        if (slot.vision_material_base == RS_NULL_HANDLE) {
            ctx.host_data->vision_material_layout.add(slot.optical_count, material_wid);
            ctx.host_data->vision_material_layout.syncDeviceLayout(ctx.vision_material_layout);
            ctx.vision_materials.resize(ctx.host_data->vision_material_layout.capacity());
            slot.vision_material_base =
                static_cast<RHandle>(ctx.host_data->vision_material_layout.segmentOffset(
                    ctx.host_data->vision_material_layout.find(material_wid)
                ));
        }

        // Build every optical's device payload host side, then write the slots in one slice.
        std::vector<RS_VisionMaterialMem<ContextType::FloatMemAccuracy>> vms(slot.optical_count);
        for (RSize k = 0; k < slot.optical_count; ++k) {
            const auto& channels = slot.opticals[k];
            // Grid handles resolve by name post texture commit.
            RS_VisionSampleInputMem<RColor3f> albedo =
                channels.albedo.input_type == RSE_VISION_SAMPLE_INPUT_CONSTANT
                    ? RS_VisionSampleInputMem<RColor3f>(channels.albedo.constant_value)
                    : RS_VisionSampleInputMem<RColor3f>(
                          tex_mgr.findTextureHandle(channels.albedo.texture_reference.name())
                      );
            RS_VisionSampleInputMem<RColor3f> roughness_metalness =
                channels.roughness_metalness.input_type == RSE_VISION_SAMPLE_INPUT_CONSTANT
                    ? RS_VisionSampleInputMem<RColor3f>(channels.roughness_metalness.constant_value)
                    : RS_VisionSampleInputMem<RColor3f>(tex_mgr.findTextureHandle(
                          channels.roughness_metalness.texture_reference.name()
                      ));
            RS_VisionSampleInputMem<RColor3f> emission_color =
                channels.emission.input_type == RSE_VISION_SAMPLE_INPUT_CONSTANT
                    ? RS_VisionSampleInputMem<RColor3f>(channels.emission.constant_value)
                    : RS_VisionSampleInputMem<RColor3f>(
                          tex_mgr.findTextureHandle(channels.emission.texture_reference.name())
                      );

            RS_VisionMaterialKeyUnion key_union{0};
            key_union.vision_material_key.material_wid = material_wid;
            key_union.vision_material_key.optical_mid = static_cast<RIndex>(k);

            auto& vm = vms[k];
            vm.vision_material_key = key_union.vision_material_key_packed;
            vm.albedo = albedo;
            vm.roughness_metalness = roughness_metalness;
            vm.emission_color = emission_color;

            const RSC_MaterialOpticalPropertySimpleMicrofacet* optical =
                opticals != nullptr
                    ? &(*opticals)[k].as<RSC_MaterialOpticalPropertySimpleMicrofacet>()
                    : nullptr;
            if (optical != nullptr) {
                vm.ior = static_cast<FloatM>(optical->ior);
                vm.emission_radiance = static_cast<FloatM>(optical->emission_radiance);
            }

            // Emission precedence over transparency over opaque, because
            // emission required special data flow in the vision system.
            RSE_VisionMaterialType inferred_type;
            if (optical != nullptr && optical->emission_radiance > 0) {
                inferred_type = RSE_VISION_MATERIAL_EMISSIVE;
            } else if (optical != nullptr && optical->is_transparent) {
                inferred_type = RSE_VISION_MATERIAL_TRANSPARENT;
            } else {
                inferred_type = RSE_VISION_MATERIAL_OPAQUE;
            }

            RS_VisionMaterialStateUnion state_union{0};
            state_union.vision_material_state.render_type = inferred_type;
            state_union.vision_material_state.albedo_input_type = channels.albedo.input_type;
            state_union.vision_material_state.roughness_metalness_input_type =
                channels.roughness_metalness.input_type;
            state_union.vision_material_state.emission_input_type = channels.emission.input_type;
            vm.state = state_union.vision_material_state_packed;
        }

        const RSize base = ctx.host_data->vision_material_layout.segmentOffset(
            ctx.host_data->vision_material_layout.find(material_wid)
        );
        ctx.vision_materials.writeSlice(vms.data(), slot.optical_count, base);

        // Context data is modified, needs to update kernel.
        _kernel_manager->markKernelModified();
    });
}

void RS_KernelMaterialManager::_freeKernelVisionSlotData(RIndex material_wid) {
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto& ctx = k_ptr->ctx;
        ctx.host_data->vision_material_layout.remove(
            ctx.host_data->vision_material_layout.find(material_wid)
        );
        ctx.host_data->vision_material_layout.syncDeviceLayout(ctx.vision_material_layout);
        ctx.vision_materials.resize(ctx.host_data->vision_material_layout.capacity());

        // Context data is modified, needs to update kernel.
        _kernel_manager->markKernelModified();
    });
}

void RS_KernelMaterialManager::_initKernelTablesData() {
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto* device_provider = _kernel_manager->getDeviceProvider();
        auto& ctx = k_ptr->ctx;
        ctx.material_friction_static_table.init(device_provider);
        ctx.material_friction_dynamic_table.init(device_provider);
        ctx.material_restitution_table.init(device_provider);
        ctx.vision_materials.init(0, device_provider);
        ctx.vision_material_layout.init(device_provider);
    });
}

void RS_KernelMaterialManager::_freeKernelTablesData() {
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto& ctx = k_ptr->ctx;
        ctx.material_friction_static_table.free();
        ctx.material_friction_dynamic_table.free();
        ctx.material_restitution_table.free();
        ctx.vision_materials.free();
        ctx.vision_material_layout.free();

        // Context data is modified, needs to update kernel.
        _kernel_manager->markKernelModified();
    });
}

void RS_KernelMaterialManager::_resizeKernelTablesData(RSize material_count) {
    if (material_count <= _current_table_dim) return;

    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto* device_provider = _kernel_manager->getDeviceProvider();
        auto& ctx = k_ptr->ctx;

        RSize old_dim = _current_table_dim;
        RSize new_dim = material_count;

        auto resize_table = [&](RS_Array<float, 2>& table, float default_value) {
            RS_Array<float, 2> new_table(device_provider);
            new_table.resize({new_dim, new_dim});
            new_table.fill(default_value, false);
            if (old_dim > 0) {
                copy2D(new_table, table, old_dim, RS_AUTO_BLOCK_SIZE, false);
            }
            device_provider->sync();
            table.free();
            table = new_table;
        };

        resize_table(ctx.material_friction_static_table, _default_u_static);
        resize_table(ctx.material_friction_dynamic_table, _default_u_dynamic);
        resize_table(ctx.material_restitution_table, _default_restitution);

        _current_table_dim = new_dim;

        // Context data is modified, needs to update kernel.
        _kernel_manager->markKernelModified();
    });
}

void RS_KernelMaterialManager::_resetKernelTableRowData(RIndex material_wid) {
    RSC_MaterialPairPropertyCoulombFriction friction;
    friction.u_static = _default_u_static;
    friction.u_dynamic = _default_u_dynamic;
    RSC_MaterialPairPropertyRestitution restitution;
    restitution.restitution = _default_restitution;
    for (const auto& [other_wid, material] : _materials) {
        _updateKernelCoulombFrictionData(material_wid, other_wid, friction);
        _updateKernelRestitutionData(material_wid, other_wid, restitution);
    }
}

void RS_KernelMaterialManager::_updateKernelCoulombFrictionData(
    RIndex gid_a,
    RIndex gid_b,
    const rsc::RSC_MaterialPairPropertyCoulombFriction& cfg
) {
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto* device_provider = _kernel_manager->getDeviceProvider();
        auto& ctx = k_ptr->ctx;
        const float us = static_cast<float>(cfg.u_static);
        const float ud = static_cast<float>(cfg.u_dynamic);

        _kernel_manager->syncKernelIfNeeded();
        castProviderPtrAndCall(device_provider, [&](auto p_ptr) {
            p_ptr->template run<RSCF_SetMaterialFriction>(
                {1, 1, true},
                ctx.material_friction_static_table,
                ctx.material_friction_dynamic_table,
                gid_a,
                gid_b,
                us,
                ud
            );
        });
    });
}

void RS_KernelMaterialManager::_updateKernelRestitutionData(
    RIndex gid_a,
    RIndex gid_b,
    const rsc::RSC_MaterialPairPropertyRestitution& cfg
) {
    castKernelPtrAndCall(&_kernel_manager->kernel, [&](auto k_ptr) {
        auto* device_provider = _kernel_manager->getDeviceProvider();
        auto& ctx = k_ptr->ctx;
        const float r = static_cast<float>(cfg.restitution);

        _kernel_manager->syncKernelIfNeeded();
        castProviderPtrAndCall(device_provider, [&](auto p_ptr) {
            p_ptr->template run<RSCF_SetMaterialRestitution>(
                {1, 1, true}, ctx.material_restitution_table, gid_a, gid_b, r
            );
        });
    });
}

/*****************************************************************
 * RS_KernelMaterialReference
 *****************************************************************/
RS_KernelMaterialReference::RS_KernelMaterialReference(
    RS_KernelManager* kernel_manager,
    std::string name
)
    : _kernel_manager(kernel_manager), _name(std::move(name)) {
    _kernel_manager->getKernelMaterialManager().referenceMaterial(_name);
}

RS_KernelMaterialReference::~RS_KernelMaterialReference() { _release(); }

RS_KernelMaterialReference::RS_KernelMaterialReference(RS_KernelMaterialReference&& other) noexcept
    : _kernel_manager(other._kernel_manager), _name(std::move(other._name)) {
    other._kernel_manager = nullptr;
}

RS_KernelMaterialReference& RS_KernelMaterialReference::operator=(
    RS_KernelMaterialReference&& other
) noexcept {
    if (this != &other) {
        _release();
        _kernel_manager = other._kernel_manager;
        _name = std::move(other._name);
        other._kernel_manager = nullptr;
    }
    return *this;
}

void RS_KernelMaterialReference::_release() {
    if (_kernel_manager == nullptr) return;
    _kernel_manager->getKernelMaterialManager().dereferenceMaterial(_name);
    _kernel_manager = nullptr;
}

}  // namespace rise
