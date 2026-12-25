/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/Console/IConsole.h>
#include <AzCore/Debug/Profiler.h>
#include <AzCore/std/smart_ptr/make_shared.h>
#include <AzCore/std/smart_ptr/unique_ptr.h>
#include <AzCore/std/containers/array.h>
#include <AzCore/std/containers/map.h>
#include <AzCore/std/containers/set.h>
#include <AzCore/Utils/TypeHash.h>

#include <System/FabricCooker.h>

// NvCloth library includes
#include <NvCloth/Range.h>
#include <NvClothExt/ClothFabricCooker.h>

namespace NvCloth
{
    AZ_CVAR(uint32_t, cloth_FabricCacheSizeKB, 32 * 1024, nullptr, AZ::ConsoleFunctorFlags::Null,
        "Memory budget in KB to keep cooked fabrics, so cloths with identical meshes are cooked only once. "
        "Simplified meshes are kept as well, with a budget of the same size. Use 0 to repeat the work every time.");

    namespace Internal
    {
        FabricId ComputeFabricId(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether)
        {
            auto hashBuffer = [](const auto& buffer, AZ::HashValue64 seed)
            {
                return buffer.empty()
                    ? seed
                    : AZ::TypeHash64(reinterpret_cast<const uint8_t*>(buffer.data()), buffer.size() * sizeof(*buffer.data()), seed);
            };

            // Only the 3 components of the gravity, the padding of Vector3 can have any value.
            AZStd::array<float, 4> parameters{ {0.0f, 0.0f, 0.0f, useGeodesicTether ? 1.0f : 0.0f} };
            fabricGravity.StoreToFloat3(parameters.data());

            AZ::HashValue64 hash = AZ::TypeHash64(parameters);
            hash = hashBuffer(particles, hash);
            hash = hashBuffer(indices, hash);

            return FabricId(static_cast<AZ::u64>(hash));
        }

        nv::cloth::BoundedData ToNvBoundedData(const void* data, size_t stride, size_t count)
        {
            nv::cloth::BoundedData boundedData;
            boundedData.data = data;
            boundedData.stride = static_cast<physx::PxU32>(stride);
            boundedData.count = static_cast<physx::PxU32>(count);
            return boundedData;
        }

        template <typename T>
        static void CopyNvRange(const nv::cloth::Range<const T>& nvRange, AZStd::vector<T>& azVector)
        {
            azVector.resize(nvRange.size());
            AZStd::copy(nvRange.begin(), nvRange.end(), azVector.begin());
        }

        void CopyCookedData(FabricCookedData::InternalCookedData& azCookedData, const nv::cloth::CookedData& nvCookedData)
        {
            azCookedData.m_numParticles = nvCookedData.mNumParticles;
            // All these are fast copies
            CopyNvRange(nvCookedData.mPhaseIndices, azCookedData.m_phaseIndices);
            CopyNvRange(nvCookedData.mPhaseTypes, azCookedData.m_phaseTypes);
            CopyNvRange(nvCookedData.mSets, azCookedData.m_sets);
            CopyNvRange(nvCookedData.mRestvalues, azCookedData.m_restValues);
            CopyNvRange(nvCookedData.mStiffnessValues, azCookedData.m_stiffnessValues);
            CopyNvRange(nvCookedData.mIndices, azCookedData.m_indices);
            CopyNvRange(nvCookedData.mAnchors, azCookedData.m_anchors);
            CopyNvRange(nvCookedData.mTetherLengths, azCookedData.m_tetherLengths);
            CopyNvRange(nvCookedData.mTriangles, azCookedData.m_triangles);
        }

        AZStd::optional<FabricCookedData> Cook(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether)
        {
            // Check if all the particles are static (inverse masses are all 0)
            const bool fullyStaticFabric = AZStd::all_of(particles.cbegin(), particles.cend(),
                [](const SimParticleFormat& particle)
                {
                    return particle.GetW() == 0.0f;
                });


            const int numIndicesPerTriangle = 3;
            const AZStd::vector<float> defaultInvMasses(particles.size(), 1.0f);

            nv::cloth::ClothMeshDesc meshDesc;
            meshDesc.setToDefault();
            meshDesc.points = ToNvBoundedData(particles.data(), sizeof(SimParticleFormat), particles.size());
            if (!fullyStaticFabric)
            {
                const int offsetToW = 3;
                meshDesc.invMasses = ToNvBoundedData(reinterpret_cast<const float*>(particles.data()) + offsetToW, sizeof(SimParticleFormat), particles.size());
            }
            else
            {
                // NvCloth doesn't support cooking a fabric where all its simulation particles are static (inverse masses are all 0.0).
                // In this situation we will cook the fabric with the default inverse masses (all 1.0). At runtime, inverse masses are
                // provided to the cloth when created, and they will override the fabric ones. NvCloth does support the cloth instance
                // to be fully static, but not the fabric.
                meshDesc.invMasses = ToNvBoundedData(defaultInvMasses.data(), sizeof(float), defaultInvMasses.size());
            }
            meshDesc.triangles = ToNvBoundedData(indices.data(), sizeof(SimIndexType) * numIndicesPerTriangle, indices.size() / numIndicesPerTriangle);
            meshDesc.flags = (sizeof(SimIndexType) == 2) ? nv::cloth::MeshFlag::e16_BIT_INDICES : 0;

            AZStd::unique_ptr<nv::cloth::ClothFabricCooker> cooker(NvClothCreateFabricCooker());
            if (!cooker ||
                !cooker->cook(meshDesc, *reinterpret_cast<const physx::PxVec3*>(&fabricGravity), useGeodesicTether))
            {
                return AZStd::nullopt;
            }

            FabricId fabricId = ComputeFabricId(particles, indices, fabricGravity, useGeodesicTether);
            if (!fabricId.IsValid())
            {
                return AZStd::nullopt;
            }

            FabricCookedData fabricData;
            fabricData.m_id = fabricId;
            fabricData.m_particles = particles;
            fabricData.m_indices = indices;
            fabricData.m_gravity = fabricGravity;
            fabricData.m_useGeodesicTether = useGeodesicTether;
            CopyCookedData(fabricData.m_internalData, cooker->getCookedData());

            return AZStd::optional<FabricCookedData>(AZStd::move(fabricData));
        }

        void WeldVertices(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& weldedParticles,
            AZStd::vector<SimIndexType>& weldedIndices,
            AZStd::vector<int>& remappedVertices,
            float weldingDistance = AZ::Constants::FloatEpsilon)
        {
            // Comparison functor for simulation particles based on the position.
            // Inverse mass is not involved in the comparison.
            struct ParticlesCompareLess
            {
                bool operator()(const SimParticleFormat& lhs, const SimParticleFormat& rhs) const
                {
                    if (!AZ::IsClose(lhs.GetX(), rhs.GetX(), m_weldingDistance))
                    {
                        return lhs.GetX() < rhs.GetX();
                    }
                    else if (!AZ::IsClose(lhs.GetY(), rhs.GetY(), m_weldingDistance))
                    {
                        return lhs.GetY() < rhs.GetY();
                    }
                    else if (!AZ::IsClose(lhs.GetZ(), rhs.GetZ(), m_weldingDistance))
                    {
                        return lhs.GetZ() < rhs.GetZ();
                    }
                    return false;
                }

                float m_weldingDistance = AZ::Constants::FloatEpsilon;
            };

            using ParticleToIndicesMap = AZStd::map<SimParticleFormat, AZStd::vector<size_t>, ParticlesCompareLess>;

            ParticleToIndicesMap particleToIndicesMap({ weldingDistance });
            for (size_t originalIndex = 0; originalIndex < particles.size(); ++originalIndex)
            {
                // To weld vertices with the same position we use a map where the key is the particle itself.
                // When inserting the particle to the map it will pick up the particle with the same position.
                auto insertedIt = particleToIndicesMap.insert({ particles[originalIndex], {} }).first;

                insertedIt->second.push_back(originalIndex);

                // Keep the minimum inverse mass value when welding particles.
                // It's OK to modify the W of the key element from the map because it's not involved in the comparison functor.
                insertedIt->first.SetW(
                    AZStd::min(
                        insertedIt->first.GetW(),
                        particles[originalIndex].GetW()));
            }

            // Compose welded particles and remapped vertices.
            int remappedIndex = 0;
            const int invalidIndex = -1;
            weldedParticles.resize_no_construct(particleToIndicesMap.size());
            remappedVertices.resize(particles.size(), invalidIndex);
            for (const auto& particleToIndicesPair : particleToIndicesMap)
            {
                weldedParticles[remappedIndex] = particleToIndicesPair.first;

                for (const size_t& originalIndex : particleToIndicesPair.second)
                {
                    remappedVertices[originalIndex] = remappedIndex;
                }

                ++remappedIndex;
            }

            // Compose welded indices.
            weldedIndices.resize_no_construct(indices.size());
            for (size_t i = 0; i < indices.size(); ++i)
            {
                const int remappedVertexIndex = remappedVertices[indices[i]];
                AZ_Assert(remappedVertexIndex >= 0, "Vertex Index %u has an invalid remapping", indices[i]);
                weldedIndices[i] = static_cast<SimIndexType>(remappedVertexIndex);
            }
        }

        void RemoveStaticTriangles(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& simplifiedParticles,
            AZStd::vector<SimIndexType>& simplifiedIndices,
            AZStd::vector<int>& remappedVertices)
        {
            using ParticleIndexSet = AZStd::set<size_t>;
            using TriangleIndices = AZStd::array<SimIndexType, 3>;

            ParticleIndexSet particleIndexSet;

            const size_t numTriangles = indices.size() / 3;
            size_t simplifiedNumTriangles = 0;

            auto isTriangleStatic = [&particles](const TriangleIndices& triangleIndices)
            {
                return (particles[triangleIndices[0]].GetW() == 0.0f)
                    && (particles[triangleIndices[1]].GetW() == 0.0f)
                    && (particles[triangleIndices[2]].GetW() == 0.0f);
            };

            // Collect all the vertices that belongs to non-static triangles
            for (size_t triangleIndex = 0; triangleIndex < numTriangles; ++triangleIndex)
            {
                const TriangleIndices triangleIndices =
                {{
                    indices[triangleIndex * 3 + 0],
                    indices[triangleIndex * 3 + 1],
                    indices[triangleIndex * 3 + 2]
                }};

                if (isTriangleStatic(triangleIndices))
                {
                    continue;
                }

                for (const auto& vertexIndex : triangleIndices)
                {
                    particleIndexSet.insert({ vertexIndex });
                }
                ++simplifiedNumTriangles;
            }

            // Compose simplified particles and remapped vertices.
            int remappedIndex = 0;
            const int invalidIndex = -1;
            simplifiedParticles.resize_no_construct(particleIndexSet.size());
            remappedVertices.resize(particles.size(), invalidIndex);
            for (const auto& particleIndex : particleIndexSet)
            {
                simplifiedParticles[remappedIndex] = particles[particleIndex];

                remappedVertices[particleIndex] = remappedIndex;

                ++remappedIndex;
            }

            // Compose simplified indices.
            size_t simplifiedIndex = 0;
            simplifiedIndices.resize_no_construct(simplifiedNumTriangles * 3);
            for (size_t triangleIndex = 0; triangleIndex < numTriangles; ++triangleIndex)
            {
                const TriangleIndices triangleIndices =
                {{
                    indices[triangleIndex * 3 + 0],
                    indices[triangleIndex * 3 + 1],
                    indices[triangleIndex * 3 + 2]
                }};

                if (isTriangleStatic(triangleIndices))
                {
                    continue;
                }

                for (const auto& vertexIndex : triangleIndices)
                {
                    const int remappedVertexIndex = remappedVertices[vertexIndex];
                    AZ_Assert(remappedVertexIndex >= 0, "Vertex Index %u has an invalid remapping", vertexIndex);
                    simplifiedIndices[simplifiedIndex++] = static_cast<SimIndexType>(remappedVertexIndex);
                }
            }
            AZ_Assert(simplifiedIndex == simplifiedIndices.size(),
                "Number of indices after removing static particles is %zu, but it's expected %zu.", simplifiedIndex, simplifiedIndices.size());
        }

        void Simplify(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& simplifiedParticles,
            AZStd::vector<SimIndexType>& simplifiedIndices,
            AZStd::vector<int>& remappedVertices,
            bool removeStaticTriangles)
        {
            // Weld vertices together
            AZStd::vector<SimParticleFormat> weldedParticles;
            AZStd::vector<SimIndexType> weldedIndices;
            AZStd::vector<int> weldedRemappedVertices;
            Internal::WeldVertices(
                particles, indices,
                weldedParticles, weldedIndices,
                weldedRemappedVertices);

            if (!removeStaticTriangles)
            {
                simplifiedParticles = AZStd::move(weldedParticles);
                simplifiedIndices = AZStd::move(weldedIndices);
                remappedVertices = AZStd::move(weldedRemappedVertices);
                return;
            }

            // Remove static particles
            AZStd::vector<int> simplifiedRemappedVertices;
            Internal::RemoveStaticTriangles(
                weldedParticles, weldedIndices,
                simplifiedParticles, simplifiedIndices,
                simplifiedRemappedVertices);

            // Compose final remapped vertices
            remappedVertices.resize_no_construct(particles.size());
            for (size_t i = 0; i < particles.size(); ++i)
            {
                const int weldedRemappedIndex = weldedRemappedVertices[i];
                remappedVertices[i] = simplifiedRemappedVertices[weldedRemappedIndex];
            }
        }

        template<typename T>
        static size_t BufferSize(const AZStd::vector<T>& buffer)
        {
            return buffer.size() * sizeof(T);
        }

        // Bitwise comparison, the same bits always give the same result.
        template<typename T>
        static bool SameContent(const AZStd::vector<T>& lhs, const AZStd::vector<T>& rhs)
        {
            return lhs.size() == rhs.size() &&
                (lhs.empty() || memcmp(lhs.data(), rhs.data(), BufferSize(lhs)) == 0);
        }

        static auto MatchesCookedData(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether)
        {
            return [&particles, &indices, &fabricGravity, useGeodesicTether](const FabricCookedData& cookedData)
            {
                return cookedData.m_useGeodesicTether == useGeodesicTether &&
                    cookedData.m_gravity == fabricGravity &&
                    SameContent(cookedData.m_particles, particles) &&
                    SameContent(cookedData.m_indices, indices);
            };
        }

        static auto MatchesSimplifiedMesh(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            bool removeStaticTriangles)
        {
            return [&particles, &indices, removeStaticTriangles](const SimplifiedMesh& simplifiedMesh)
            {
                return simplifiedMesh.m_removeStaticTriangles == removeStaticTriangles &&
                    SameContent(simplifiedMesh.m_particles, particles) &&
                    SameContent(simplifiedMesh.m_indices, indices);
            };
        }
    }

    FabricCookedDataCache::CookedDataPtr FabricCookedDataCache::Find(
        const AZStd::vector<SimParticleFormat>& particles,
        const AZStd::vector<SimIndexType>& indices,
        const AZ::Vector3& fabricGravity,
        bool useGeodesicTether)
    {
        return FindValue(Internal::MatchesCookedData(particles, indices, fabricGravity, useGeodesicTether));
    }

    void FabricCookedDataCache::Add(const FabricCookedData& cookedData, size_t maxMemoryBytes)
    {
        AddValue(
            AZStd::make_shared<FabricCookedData>(cookedData), CalculateMemory(cookedData), maxMemoryBytes,
            Internal::MatchesCookedData(
                cookedData.m_particles, cookedData.m_indices, cookedData.m_gravity, cookedData.m_useGeodesicTether));
    }

    size_t FabricCookedDataCache::CalculateMemory(const FabricCookedData& cookedData)
    {
        const FabricCookedData::InternalCookedData& internalData = cookedData.m_internalData;
        return sizeof(FabricCookedData)
            + Internal::BufferSize(cookedData.m_particles)
            + Internal::BufferSize(cookedData.m_indices)
            + Internal::BufferSize(internalData.m_phaseIndices)
            + Internal::BufferSize(internalData.m_phaseTypes)
            + Internal::BufferSize(internalData.m_sets)
            + Internal::BufferSize(internalData.m_restValues)
            + Internal::BufferSize(internalData.m_stiffnessValues)
            + Internal::BufferSize(internalData.m_indices)
            + Internal::BufferSize(internalData.m_anchors)
            + Internal::BufferSize(internalData.m_tetherLengths)
            + Internal::BufferSize(internalData.m_triangles);
    }

    SimplifiedMeshCache::SimplifiedMeshPtr SimplifiedMeshCache::Find(
        const AZStd::vector<SimParticleFormat>& particles,
        const AZStd::vector<SimIndexType>& indices,
        bool removeStaticTriangles)
    {
        return FindValue(Internal::MatchesSimplifiedMesh(particles, indices, removeStaticTriangles));
    }

    void SimplifiedMeshCache::Add(SimplifiedMeshPtr simplifiedMesh, size_t maxMemoryBytes)
    {
        const SimplifiedMesh& mesh = *simplifiedMesh;
        AddValue(
            simplifiedMesh, CalculateMemory(mesh), maxMemoryBytes,
            Internal::MatchesSimplifiedMesh(mesh.m_particles, mesh.m_indices, mesh.m_removeStaticTriangles));
    }

    size_t SimplifiedMeshCache::CalculateMemory(const SimplifiedMesh& simplifiedMesh)
    {
        return sizeof(SimplifiedMesh)
            + Internal::BufferSize(simplifiedMesh.m_particles)
            + Internal::BufferSize(simplifiedMesh.m_indices)
            + Internal::BufferSize(simplifiedMesh.m_simplifiedParticles)
            + Internal::BufferSize(simplifiedMesh.m_simplifiedIndices)
            + Internal::BufferSize(simplifiedMesh.m_remappedVertices);
    }

    AZStd::optional<FabricCookedData> FabricCooker::CookFabric(
        const AZStd::vector<SimParticleFormat>& particles,
        const AZStd::vector<SimIndexType>& indices,
        const AZ::Vector3& fabricGravity,
        bool useGeodesicTether)
    {
        AZ_PROFILE_FUNCTION(Cloth);

        const size_t cacheMemoryBudget = static_cast<size_t>(cloth_FabricCacheSizeKB) * 1024;
        if (cacheMemoryBudget == 0)
        {
            m_cookedDataCache.Clear();
            return Internal::Cook(particles, indices, fabricGravity, useGeodesicTether);
        }

        if (FabricCookedDataCache::CookedDataPtr cachedData =
                m_cookedDataCache.Find(particles, indices, fabricGravity, useGeodesicTether))
        {
            return *cachedData;
        }

        // The cache is not locked while cooking, so different fabrics can be cooked at the same time.
        AZStd::optional<FabricCookedData> cookedData = Internal::Cook(particles, indices, fabricGravity, useGeodesicTether);
        if (cookedData)
        {
            m_cookedDataCache.Add(*cookedData, cacheMemoryBudget);
        }
        return cookedData;
    }

    void FabricCooker::SimplifyMesh(
        const AZStd::vector<SimParticleFormat>& particles,
        const AZStd::vector<SimIndexType>& indices,
        AZStd::vector<SimParticleFormat>& simplifiedParticles,
        AZStd::vector<SimIndexType>& simplifiedIndices,
        AZStd::vector<int>& remappedVertices,
        bool removeStaticTriangles)
    {
        AZ_PROFILE_FUNCTION(Cloth);

        const size_t cacheMemoryBudget = static_cast<size_t>(cloth_FabricCacheSizeKB) * 1024;
        if (cacheMemoryBudget == 0)
        {
            m_simplifiedMeshCache.Clear();
            Internal::Simplify(
                particles, indices,
                simplifiedParticles, simplifiedIndices,
                remappedVertices, removeStaticTriangles);
            return;
        }

        SimplifiedMeshCache::SimplifiedMeshPtr simplifiedMesh = m_simplifiedMeshCache.Find(particles, indices, removeStaticTriangles);
        if (!simplifiedMesh)
        {
            auto newSimplifiedMesh = AZStd::make_shared<SimplifiedMesh>();
            newSimplifiedMesh->m_particles = particles;
            newSimplifiedMesh->m_indices = indices;
            newSimplifiedMesh->m_removeStaticTriangles = removeStaticTriangles;
            Internal::Simplify(
                particles, indices,
                newSimplifiedMesh->m_simplifiedParticles, newSimplifiedMesh->m_simplifiedIndices,
                newSimplifiedMesh->m_remappedVertices, removeStaticTriangles);
            simplifiedMesh = AZStd::move(newSimplifiedMesh);
            m_simplifiedMeshCache.Add(simplifiedMesh, cacheMemoryBudget);
        }

        simplifiedParticles = simplifiedMesh->m_simplifiedParticles;
        simplifiedIndices = simplifiedMesh->m_simplifiedIndices;
        remappedVertices = simplifiedMesh->m_remappedVertices;
    }
} // namespace NvCloth
