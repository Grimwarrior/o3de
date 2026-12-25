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
    //! Keeps the most recently used values within a memory budget.
    //!
    //! Values are found by comparing their content, never by a hash alone. A mesh whose content changes
    //! (for example when its asset is reloaded) simply doesn't match and its old value is dropped once
    //! the memory budget needs the space.
    //!
    //! @note It's safe to use from several threads.
    template<typename T>
    class RecentlyUsedCache
    {
    public:
        using ValuePtr = AZStd::shared_ptr<const T>;

        void Clear()
        {
            AZStd::scoped_lock lock(m_mutex);
            m_entries.clear();
            m_memoryUsed = 0;
        }

        size_t GetCount() const
        {
            AZStd::scoped_lock lock(m_mutex);
            return m_entries.size();
        }

        size_t GetMemoryUsed() const
        {
            AZStd::scoped_lock lock(m_mutex);
            return m_memoryUsed;
        }

        //! Number of times a stored value has been found and returned.
        size_t GetHitCount() const
        {
            AZStd::scoped_lock lock(m_mutex);
            return m_hitCount;
        }

    protected:
        //! Returns the stored value for which matches(value) is true or nullptr if there is none.
        template<typename Matches>
        ValuePtr FindValue(const Matches& matches)
        {
            AZStd::scoped_lock lock(m_mutex);
            ValuePtr value = FindAndMarkAsUsed(matches);
            if (value)
            {
                ++m_hitCount;
            }
            return value;
        }

        //! Stores a value, dropping the least recently used ones until all fit in the budget.
        //! Nothing is stored when the value is larger than the whole budget or there is already one that matches.
        template<typename Matches>
        void AddValue(ValuePtr value, size_t memory, size_t maxMemoryBytes, const Matches& matches)
        {
            if (memory > maxMemoryBytes)
            {
                return;
            }

            AZStd::scoped_lock lock(m_mutex);

            // Another thread might have added the same value in the meantime.
            if (FindAndMarkAsUsed(matches))
            {
                return;
            }

            while (!m_entries.empty() && m_memoryUsed > maxMemoryBytes - memory)
            {
                m_memoryUsed -= m_entries.back().m_memory;
                m_entries.pop_back();
            }
            m_entries.push_front(Entry{ AZStd::move(value), memory });
            m_memoryUsed += memory;
        }

    private:
        struct Entry
        {
            ValuePtr m_value;
            size_t m_memory = 0;
        };

        // It expects the mutex to be already locked.
        template<typename Matches>
        ValuePtr FindAndMarkAsUsed(const Matches& matches)
        {
            for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            {
                if (matches(*it->m_value))
                {
                    m_entries.splice(m_entries.begin(), m_entries, it); // Now it's the most recently used
                    return m_entries.front().m_value;
                }
            }
            return nullptr;
        }

        mutable AZStd::mutex m_mutex;
        AZStd::list<Entry> m_entries; // Sorted from most to least recently used
        size_t m_memoryUsed = 0;
        size_t m_hitCount = 0;
    };

    //! Keeps the most recently used fabric cooked data, so cooking the same inputs again returns
    //! the previous result instead of repeating the work.
    class FabricCookedDataCache
        : public RecentlyUsedCache<FabricCookedData>
    {
    public:
        using CookedDataPtr = ValuePtr;

        //! Returns the cooked data stored for these inputs or nullptr if there is none.
        CookedDataPtr Find(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether);

        //! Stores cooked data, dropping the least recently used entries until all fit in the budget.
        //! Cooked data larger than the whole budget is not stored.
        void Add(const FabricCookedData& cookedData, size_t maxMemoryBytes);

        //! Memory used by the buffers of a cooked data.
        static size_t CalculateMemory(const FabricCookedData& cookedData);
    };

    //! Result of simplifying a mesh together with the inputs it was created from.
    struct SimplifiedMesh
    {
        // Inputs
        AZStd::vector<SimParticleFormat> m_particles;
        AZStd::vector<SimIndexType> m_indices;
        bool m_removeStaticTriangles = true;

        // Results
        AZStd::vector<SimParticleFormat> m_simplifiedParticles;
        AZStd::vector<SimIndexType> m_simplifiedIndices;
        AZStd::vector<int> m_remappedVertices;
    };

    //! Keeps the most recently used simplified meshes, so simplifying the same mesh again returns
    //! the previous result instead of repeating the work.
    class SimplifiedMeshCache
        : public RecentlyUsedCache<SimplifiedMesh>
    {
    public:
        using SimplifiedMeshPtr = ValuePtr;

        //! Returns the simplified mesh stored for these inputs or nullptr if there is none.
        SimplifiedMeshPtr Find(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            bool removeStaticTriangles);

        //! Stores a simplified mesh, dropping the least recently used entries until all fit in the budget.
        //! A mesh larger than the whole budget is not stored.
        void Add(SimplifiedMeshPtr simplifiedMesh, size_t maxMemoryBytes);

        //! Memory used by the buffers of a simplified mesh.
        static size_t CalculateMemory(const SimplifiedMesh& simplifiedMesh);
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

        const SimplifiedMeshCache& GetSimplifiedMeshCache() const
        {
            return m_simplifiedMeshCache;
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
        SimplifiedMeshCache m_simplifiedMeshCache;
    };
} // namespace NvCloth
