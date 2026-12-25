/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/EnumUtils.hpp"
#include "../world/MapLimits.h"
#include "EntityBase.h"

#include <array>
#include <list>
#include <memory>
#include <string>
#include <vector>

struct CoordsXY;

namespace OpenRCT2
{
    constexpr uint16_t kMaxEntities = 65535;
    constexpr uint16_t kMaxMiscEntities = 6400;

    // The spatial index has 10 bits for each coordinate of the tile. It is divided into blocks of 32 x 32 tiles, which
    // only exist where entities have been.
    constexpr uint32_t kSpatialIndexBits = 10;
    constexpr uint32_t kSpatialBlockBits = 5;
    constexpr uint32_t kSpatialBlockTiles = 1u << (2 * kSpatialBlockBits);
    constexpr uint32_t kNumSpatialBlocks = 1u << (2 * (kSpatialIndexBits - kSpatialBlockBits));
    constexpr uint32_t kSpatialIndexNullBucket = 1u << (2 * kSpatialIndexBits);
    static_assert(kMaximumMapSizeTechnical <= (1u << kSpatialIndexBits));

    constexpr uint32_t kInvalidSpatialIndex = 0xFFFFFFFFu;
    constexpr uint32_t kSpatialIndexDirtyMask = 1u << 31;

    union Entity_t
    {
        uint8_t pad00[0x200];
        EntityBase base;
        Entity_t()
            : pad00()
        {
        }
    };

#pragma pack(push, 1)
    struct EntitiesChecksum
    {
        std::array<std::byte, 20> raw;

        std::string toString() const;
    };
#pragma pack(pop)

    template<typename T>
    class EntityList;

    class EntityRegistry
    {
    private:
        // Memory for the entities is only used when they are needed, all of them would take 32 MB.
        static constexpr uint32_t kEntitiesPerPage = 64;
        using EntityPage = std::array<Entity_t, kEntitiesPerPage>;
        std::array<std::unique_ptr<EntityPage>, kMaxEntities / kEntitiesPerPage + 1> _pages;
        std::array<std::list<EntityId>, EnumValue(EntityType::count)> _entityLists;
        std::vector<EntityId> _freeIdList;

        bool _entityFlashingList[kMaxEntities];

        using SpatialBlock = std::array<std::vector<EntityId>, kSpatialBlockTiles>;
        std::array<std::unique_ptr<SpatialBlock>, kNumSpatialBlocks> _entitySpatialIndex;
        std::vector<EntityId> _entitySpatialNullBucket;
        // Entities marked with kSpatialIndexDirtyMask since the last updateEntitiesSpatialIndex
        std::vector<EntityId> _entitySpatialDirty;

    public:
        uint16_t getEntityListCount(EntityType type);
        uint16_t getNumFreeEntities();

        EntityBase* getEntity(EntityId entityId);

        template<typename T>
        T* getEntity(EntityId entityId)
        {
            auto* ent = getEntity(entityId);
            if (ent == nullptr)
            {
                return nullptr;
            }
            if constexpr (std::is_same_v<T, EntityBase>)
            {
                return ent;
            }
            else
            {
                return ent->as<T>();
            }
        }

        EntityBase* tryGetEntity(EntityId spriteIndex);

        template<typename T>
        T* tryGetEntity(EntityId entityId)
        {
            auto* ent = tryGetEntity(entityId);
            if (ent == nullptr)
            {
                return nullptr;
            }
            if constexpr (std::is_same_v<T, EntityBase>)
            {
                return ent;
            }
            else
            {
                return ent->as<T>();
            }
        }

        const std::vector<EntityId>& getEntityTileList(const CoordsXY& spritePos);

        EntityBase* createEntity(EntityType type);

        template<typename T>
        T* createEntity()
        {
            return static_cast<T*>(createEntity(T::kEntityType));
        }

        // Use only with imports that must happen at a specified index
        EntityBase* createEntityAt(EntityId index, EntityType type);
        // Use only with imports that must happen at a specified index
        template<typename T>
        T* createEntityAt(EntityId index)
        {
            return static_cast<T*>(createEntityAt(index, T::kEntityType));
        }

        const std::list<EntityId>& getEntityList(EntityType id);
        uint16_t getMiscEntityCount();

        void resetAllEntities();
        void resetEntitySpatialIndices();

#ifndef DISABLE_NETWORK

        template<typename T>
        void networkSerialseEntityType(DataSerialiser& ds)
        {
            for (auto* ent : EntityList<T>())
            {
                ent->serialise(ds);
            }
        }

        template<typename... T>
        void networkSerialiseEntityTypes(DataSerialiser& ds)
        {
            (networkSerialseEntityType<T>(ds), ...);
        }

#endif // DISABLE_NETWORK

        EntitiesChecksum getAllEntitiesChecksum();

        template<typename T>
        void miscUpdateAllType()
        {
            for (auto misc : EntityList<T>())
            {
                misc->update();
            }
        }

        template<typename... T>
        void miscUpdateAllTypes()
        {
            (miscUpdateAllType<T>(), ...);
        }

        void updateAllMiscEntities();
        void updateMoneyEffect();
        void entityRemove(EntityBase* entity);
        uint16_t removeFloatingEntities();
        void updateEntitiesSpatialIndex();
        void updateEntitySpatialIndex(EntityBase& entity);
        void markEntitySpatialIndexDirty(EntityBase& entity);

        void entitySetFlashing(EntityBase* entity, bool flashing);
        bool entityGetFlashing(EntityBase* entity);

    private:
        void resetEntityLists();
        void resetFreeIds();
        void entityReset(EntityBase& entity);
        void addToEntityList(EntityBase& entity);
        void addToFreeList(EntityId index);
        void removeFromEntityList(EntityBase& entity);
        void prepareNewEntity(EntityBase& base, EntityType type);
        void entitySpatialInsert(EntityBase& entity, const CoordsXY& newLoc);
        void entitySpatialRemove(EntityBase& entity);
        std::vector<EntityId>& getSpatialVector(uint32_t spatialIndex);
        EntityBase* getOrAddEntity(EntityId entityId);
        void freeEntity(EntityBase& entity);
    };

} // namespace OpenRCT2
