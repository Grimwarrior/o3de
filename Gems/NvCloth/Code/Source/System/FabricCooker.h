/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AzCore/RTTI/RTTI.h>
#include <AzCore/Interface/Interface.h>
#include <AzCore/std/containers/list.h>
#include <AzCore/std/parallel/mutex.h>
#include <AzCore/std/smart_ptr/shared_ptr.h>

#include <NvCloth/IFabricCooker.h>

namespace NvCloth
{
    //! Keeps the most recently used fabric cooked data, so cooking the same inputs again returns
    //! the previous result instead of repeating the work.
    //!
    //! Entries are matched by comparing the whole cooking input (particles, indices, gravity and tether mode),
    //! never by a hash alone. A mesh whose content changes (for example when its asset is reloaded) simply
    //! doesn't match and its old entry is dropped once the memory budget needs the space.
    //!
    //! @note It's safe to use from several threads.
    class FabricCookedDataCache
    {
    public:
        using CookedDataPtr = AZStd::shared_ptr<const FabricCookedData>;

        //! Returns the cooked data stored for these inputs or nullptr if there is none.
        CookedDataPtr Find(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether);

        //! Stores cooked data, dropping the least recently used entries until all fit in the budget.
        //! Cooked data larger than the whole budget is not stored.
        void Add(const FabricCookedData& cookedData, size_t maxMemoryBytes);

        void Clear();

        size_t GetCount() const;
        size_t GetMemoryUsed() const;

        //! Number of times Find has returned stored cooked data.
        size_t GetHitCount() const;

        //! Memory used by the buffers of a cooked data.
        static size_t CalculateMemory(const FabricCookedData& cookedData);

    private:
        struct Entry
        {
            CookedDataPtr m_cookedData;
            size_t m_memory = 0;
        };

        // These expect the mutex to be already locked.
        CookedDataPtr FindAndMarkAsUsed(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether);
        void EvictUntilFits(size_t maxMemoryBytes);

        mutable AZStd::mutex m_mutex;
        AZStd::list<Entry> m_entries; // Sorted from most to least recently used
        size_t m_memoryUsed = 0;
        size_t m_hitCount = 0;
    };

    //! Implementation of the IFabricCooker interface.
    class FabricCooker
        : public AZ::Interface<IFabricCooker>::Registrar
    {
    public:
        AZ_RTTI(FabricCooker, "{14EC2D3E-A36C-466E-BBDB-462A9194586E}", IFabricCooker);

        const FabricCookedDataCache& GetCookedDataCache() const
        {
            return m_cookedDataCache;
        }

    protected:
        // IFabricCooker overrides ...
        AZStd::optional<FabricCookedData> CookFabric(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity = AZ::Vector3(0.0f, 0.0f, -9.81f),
            bool useGeodesicTether = true) override;
        void SimplifyMesh(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& simplifiedParticles,
            AZStd::vector<SimIndexType>& simplifiedIndices,
            AZStd::vector<int>& remappedVertices,
            bool removeStaticTriangles = true) override;

    private:
        FabricCookedDataCache m_cookedDataCache;
    };
} // namespace NvCloth
