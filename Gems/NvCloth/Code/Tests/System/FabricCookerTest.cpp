/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AZTestShared/Math/MathTestHelpers.h>

#include <AzCore/Interface/Interface.h>
#include <AzCore/UnitTest/UnitTest.h>

#include <UnitTestHelper.h>
#include <TriangleInputHelper.h>

#include <AzCore/std/parallel/thread.h>

#include <NvCloth/IFabricCooker.h>
#include <NvCloth/IClothSystem.h>
#include <NvCloth/ICloth.h>
#include <System/FabricCooker.h>
#include <System/SystemComponent.h>

namespace NvCloth
{
    namespace Internal
    {
        FabricId ComputeFabricId(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether);
        void CopyCookedData(FabricCookedData::InternalCookedData& azCookedData, const nv::cloth::CookedData& nvCookedData);
        AZStd::optional<FabricCookedData> Cook(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            const AZ::Vector3& fabricGravity,
            bool useGeodesicTether);
        void WeldVertices(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& weldedParticles,
            AZStd::vector<SimIndexType>& weldedIndices,
            AZStd::vector<int>& remappedVertices,
            float weldingDistance = AZ::Constants::FloatEpsilon);
        void RemoveStaticTriangles(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& simplifiedParticles,
            AZStd::vector<SimIndexType>& simplifiedIndices,
            AZStd::vector<int>& remappedVertices);
        void Simplify(
            const AZStd::vector<SimParticleFormat>& particles,
            const AZStd::vector<SimIndexType>& indices,
            AZStd::vector<SimParticleFormat>& simplifiedParticles,
            AZStd::vector<SimIndexType>& simplifiedIndices,
            AZStd::vector<int>& remappedVertices,
            bool removeStaticTriangles);
    } // namespace Internal
} // namespace NvCloth

namespace UnitTest
{
    TEST(NvClothSystem, FactoryCooker_ComputeFabricIdWithNoData_IsValid)
    {
        NvCloth::FabricId fabricId = NvCloth::Internal::ComputeFabricId({}, {}, {}, false);

        EXPECT_TRUE(fabricId.IsValid());
    }

    TEST(NvClothSystem, FactoryCooker_ComputeFabricIdWithData_IsValid)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> particles = {{
            NvCloth::SimParticleFormat(1.0f,0.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,1.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,0.0f,1.0f,1.0f),
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{
            0, 1, 2
        }};
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        NvCloth::FabricId fabricId = NvCloth::Internal::ComputeFabricId(particles, indices, gravity, useGeodesicTether);

        EXPECT_TRUE(fabricId.IsValid());
    }

    TEST(NvClothSystem, FactoryCooker_ComputeFabricIdsWithDifferentGravityParameter_ResultInDifferentIDs)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> particles = {{
            NvCloth::SimParticleFormat(1.0f,0.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,1.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,0.0f,1.0f,1.0f),
        } };
        const AZStd::vector<NvCloth::SimIndexType> indices = {{
            0, 1, 2
        }};
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        NvCloth::FabricId fabricId1 = NvCloth::Internal::ComputeFabricId(particles, indices, gravity, useGeodesicTether);
        NvCloth::FabricId fabricId2 = NvCloth::Internal::ComputeFabricId(particles, indices, 0.5f * gravity, useGeodesicTether);

        EXPECT_TRUE(fabricId1.IsValid());
        EXPECT_TRUE(fabricId2.IsValid());
        EXPECT_NE(fabricId1, fabricId2);
    }

    TEST(NvClothSystem, FactoryCooker_ComputeFabricIdsWithDifferentUseGeodesicTetherParameter_ResultInDifferentIDs)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> particles = {{
            NvCloth::SimParticleFormat(1.0f,0.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,1.0f,0.0f,1.0f),
            NvCloth::SimParticleFormat(0.0f,0.0f,1.0f,1.0f),
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{
            0, 1, 2
        }};
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        NvCloth::FabricId fabricId1 = NvCloth::Internal::ComputeFabricId(particles, indices, gravity, useGeodesicTether);
        NvCloth::FabricId fabricId2 = NvCloth::Internal::ComputeFabricId(particles, indices, gravity, !useGeodesicTether);

        EXPECT_TRUE(fabricId1.IsValid());
        EXPECT_TRUE(fabricId2.IsValid());
        EXPECT_NE(fabricId1, fabricId2);
    }

    TEST(NvClothSystem, FactoryCooker_ComputeFabricIdsWithDifferentMesh_ResultInDifferentIDs)
    {
        const TriangleInput plane = CreatePlane(1.0f, 1.0f, 3, 3);
        TriangleInput otherVertices = plane;
        otherVertices.m_vertices.back().SetW(0.5f);
        TriangleInput otherIndices = plane;
        AZStd::swap(otherIndices.m_indices[0], otherIndices.m_indices[1]);
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);

        const NvCloth::FabricId id = NvCloth::Internal::ComputeFabricId(plane.m_vertices, plane.m_indices, gravity, true);

        EXPECT_EQ(id, NvCloth::Internal::ComputeFabricId(plane.m_vertices, plane.m_indices, gravity, true));
        EXPECT_NE(id, NvCloth::Internal::ComputeFabricId(otherVertices.m_vertices, otherVertices.m_indices, gravity, true));
        EXPECT_NE(id, NvCloth::Internal::ComputeFabricId(otherIndices.m_vertices, otherIndices.m_indices, gravity, true));
    }

    TEST(NvClothSystem, FactoryCooker_CopyInternalCookedDataEmpty_CopiedDataIsEmpty)
    {
        nv::cloth::CookedData nvCookedData;
        nvCookedData.mNumParticles = 0;

        NvCloth::FabricCookedData::InternalCookedData azCookedData;
        NvCloth::Internal::CopyCookedData(azCookedData, nvCookedData);

        EXPECT_EQ(azCookedData.m_numParticles, 0);
        EXPECT_TRUE(azCookedData.m_phaseIndices.empty());
        EXPECT_TRUE(azCookedData.m_phaseTypes.empty());
        EXPECT_TRUE(azCookedData.m_sets.empty());
        EXPECT_TRUE(azCookedData.m_restValues.empty());
        EXPECT_TRUE(azCookedData.m_stiffnessValues.empty());
        EXPECT_TRUE(azCookedData.m_indices.empty());
        EXPECT_TRUE(azCookedData.m_anchors.empty());
        EXPECT_TRUE(azCookedData.m_tetherLengths.empty());
        EXPECT_TRUE(azCookedData.m_triangles.empty());
        ExpectEq(azCookedData, nvCookedData);
    }

    TEST(NvClothSystem, FactoryCooker_CopyInternalCookedData_CopiedDataMatchesSource)
    {
        nv::cloth::CookedData nvCookedData;
        nvCookedData.mNumParticles = 0;

        NvCloth::FabricCookedData::InternalCookedData azCookedData;
        NvCloth::Internal::CopyCookedData(azCookedData, nvCookedData);

        ExpectEq(azCookedData, nvCookedData);
    }

    TEST(NvClothSystem, FactoryCooker_CookEmptyMesh_ReturnsNoData)
    {
        AZ_TEST_START_TRACE_SUPPRESSION;
        EXPECT_TRUE(NvCloth::SystemComponent::CheckLastClothError());

        AZStd::optional<NvCloth::FabricCookedData> fabricCookedData = NvCloth::Internal::Cook({}, {}, {}, false);

        NvCloth::SystemComponent::ResetLastClothError(); // Reset the nvcloth error left in SystemComponent
        AZ_TEST_STOP_TRACE_SUPPRESSION(1); // Expect 1 error

        EXPECT_FALSE(fabricCookedData.has_value());
    }

    TEST(NvClothSystem, FactoryCooker_CookWithIncorrectIndices_ReturnsNoData)
    {
        const AZStd::vector<NvCloth::SimIndexType> incorrectIndices = {{ 0, 1 }}; // Use incorrect number of indices for a triangle (multiple of 3)

        AZ_TEST_START_TRACE_SUPPRESSION;
        EXPECT_TRUE(NvCloth::SystemComponent::CheckLastClothError());

        AZStd::optional<NvCloth::FabricCookedData> fabricCookedData = NvCloth::Internal::Cook({}, incorrectIndices, {}, false);

        NvCloth::SystemComponent::ResetLastClothError(); // Reset the nvcloth error left in SystemComponent
        AZ_TEST_STOP_TRACE_SUPPRESSION(1); // Expect 1 error

        EXPECT_FALSE(fabricCookedData.has_value());
    }

    TEST(NvClothSystem, FactoryCooker_CookTriangle_CooksDataCorrectly)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 0.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f, 0.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(0.0f, 1.0f, 0.0f, 1.0f),
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = { {0, 1, 2} };
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        AZStd::optional<NvCloth::FabricCookedData> fabricCookedData =
            NvCloth::Internal::Cook(vertices, indices, gravity, useGeodesicTether);

        EXPECT_TRUE(fabricCookedData.has_value());
        EXPECT_TRUE(fabricCookedData->m_id.IsValid());
        EXPECT_THAT(fabricCookedData->m_particles, ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), vertices));
        EXPECT_EQ(fabricCookedData->m_indices, indices);
        EXPECT_THAT(fabricCookedData->m_gravity, IsCloseTolerance(gravity, Tolerance));
        EXPECT_EQ(fabricCookedData->m_useGeodesicTether, useGeodesicTether);
        EXPECT_EQ(fabricCookedData->m_internalData.m_numParticles, vertices.size());
    }

    TEST(NvClothSystem, FactoryCooker_CookTriangleAllStatic_CooksDataCorrectly)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 0.0f, 0.0f, 0.0f),
            NvCloth::SimParticleFormat(1.0f, 0.0f, 0.0f, 0.0f),
            NvCloth::SimParticleFormat(0.0f, 1.0f, 0.0f, 0.0f),
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2 }};
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        AZStd::optional<NvCloth::FabricCookedData> fabricCookedData =
            NvCloth::Internal::Cook(vertices, indices, gravity, useGeodesicTether);

        EXPECT_TRUE(fabricCookedData.has_value());
        EXPECT_TRUE(fabricCookedData->m_id.IsValid());
        EXPECT_THAT(fabricCookedData->m_particles, ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), vertices));
        EXPECT_EQ(fabricCookedData->m_indices, indices);
        EXPECT_THAT(fabricCookedData->m_gravity, IsCloseTolerance(gravity, Tolerance));
        EXPECT_EQ(fabricCookedData->m_useGeodesicTether, useGeodesicTether);
        EXPECT_EQ(fabricCookedData->m_internalData.m_numParticles, vertices.size());
    }

    TEST(NvClothSystem, FactoryCooker_CookMesh_CooksDataCorrectly)
    {
        const float width = 1.0f;
        const float height = 1.0f;
        const AZ::u32 segmentsX = 10;
        const AZ::u32 segmentsY = 10;
        const AZ::Vector3 gravity(0.0f, 0.0f, -9.8f);
        const bool useGeodesicTether = true;

        const TriangleInput planeXY = CreatePlane(width, height, segmentsX, segmentsY);

        AZStd::optional<NvCloth::FabricCookedData> fabricCookedData =
            NvCloth::Internal::Cook(planeXY.m_vertices, planeXY.m_indices, gravity, useGeodesicTether);

        EXPECT_TRUE(fabricCookedData.has_value());
        EXPECT_TRUE(fabricCookedData->m_id.IsValid());
        EXPECT_THAT(fabricCookedData->m_particles, ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), planeXY.m_vertices));
        EXPECT_EQ(fabricCookedData->m_indices, planeXY.m_indices);
        EXPECT_THAT(fabricCookedData->m_gravity, IsCloseTolerance(gravity, Tolerance));
        EXPECT_EQ(fabricCookedData->m_useGeodesicTether, useGeodesicTether);
        EXPECT_EQ(fabricCookedData->m_internalData.m_numParticles, planeXY.m_vertices.size());
    }

    TEST(NvClothSystem, FactoryCooker_WeldVerticesEmptyMesh_ReturnsEmptyData)
    {
        AZStd::vector<NvCloth::SimParticleFormat> weldedVertices;
        AZStd::vector<NvCloth::SimIndexType> weldedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::WeldVertices({}, {}, weldedVertices, weldedIndices, remappedVertices);

        EXPECT_TRUE(weldedVertices.empty());
        EXPECT_TRUE(weldedIndices.empty());
        EXPECT_TRUE(remappedVertices.empty());
    }

    TEST(NvClothSystem, FactoryCooker_WeldVerticesTriangle_KeepsLowestInverseMass)
    {
        const AZ::Vector3 vertexPosition(100.2f, 300.2f, -30.62f);
        const size_t expectedSizeAfterWelding = 1;
        const float lowestInverseMass = 0.2f;

        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat::CreateFromVector3AndFloat(vertexPosition, 1.0f),
            NvCloth::SimParticleFormat::CreateFromVector3AndFloat(vertexPosition, lowestInverseMass), // This vertex has the lowest inverse mass
            NvCloth::SimParticleFormat::CreateFromVector3AndFloat(vertexPosition, 0.5f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2 }};

        AZStd::vector<NvCloth::SimParticleFormat> weldedVertices;
        AZStd::vector<NvCloth::SimIndexType> weldedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::WeldVertices(vertices, indices, weldedVertices, weldedIndices, remappedVertices);

        ASSERT_EQ(weldedVertices.size(), expectedSizeAfterWelding);
        EXPECT_THAT(weldedVertices[0].GetAsVector3(), IsCloseTolerance(vertexPosition, Tolerance));
        EXPECT_NEAR(weldedVertices[0].GetW(), lowestInverseMass, Tolerance);
    }

    TEST(NvClothSystem, FactoryCooker_WeldVerticesSquareWithDuplicatedVertices_DuplicatedVerticesAreRemoved)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat( 1.0f, 1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 1.0f),

            NvCloth::SimParticleFormat( 1.0f, 1.0f, 0.0f, 1.0f), // Duplicated vertex
            NvCloth::SimParticleFormat( 1.0f,-1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 1.0f)  // Duplicated vertex
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2, 3, 4, 5 }};
        const size_t expectedSizeAfterWelding = vertices.size() - 2;

        AZStd::vector<NvCloth::SimParticleFormat> weldedVertices;
        AZStd::vector<NvCloth::SimIndexType> weldedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::WeldVertices(vertices, indices, weldedVertices, weldedIndices, remappedVertices);

        ASSERT_EQ(weldedVertices.size(), expectedSizeAfterWelding);
        ASSERT_EQ(weldedIndices.size(), indices.size());
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            EXPECT_GE(remappedVertices[i], 0);
            EXPECT_LT(remappedVertices[i], weldedVertices.size());
            EXPECT_THAT(weldedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
        }

        for (size_t i = 0; i < weldedIndices.size(); ++i)
        {
            EXPECT_GE(weldedIndices[i], 0);
            EXPECT_LT(weldedIndices[i], weldedVertices.size());
            EXPECT_EQ(weldedIndices[i], remappedVertices[indices[i]]);
            EXPECT_THAT(weldedVertices[weldedIndices[i]], IsCloseTolerance(vertices[indices[i]], Tolerance));
        }
    }

    TEST(NvClothSystem, FactoryCooker_WeldVerticesTrianglesWithoutDuplicatedVertices_ResultIsTheSame)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 1.0f),

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2, 3, 4, 5 }};

        AZStd::vector<NvCloth::SimParticleFormat> weldedVertices;
        AZStd::vector<NvCloth::SimIndexType> weldedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::WeldVertices(vertices, indices, weldedVertices, weldedIndices, remappedVertices);

        // The result after calling WeldVertices is expected to have the same size.
        // The vertices inside will be reordered though due to the welding process.
        ASSERT_EQ(weldedVertices.size(), vertices.size());
        ASSERT_EQ(weldedIndices.size(), indices.size());
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            EXPECT_GE(remappedVertices[i], 0);
            EXPECT_LT(remappedVertices[i], weldedVertices.size());
            EXPECT_THAT(weldedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
        }

        for (size_t i = 0; i < weldedIndices.size(); ++i)
        {
            EXPECT_GE(weldedIndices[i], 0);
            EXPECT_LT(weldedIndices[i], weldedVertices.size());
            EXPECT_EQ(weldedIndices[i], remappedVertices[indices[i]]);
            EXPECT_THAT(weldedVertices[weldedIndices[i]], IsCloseTolerance(vertices[indices[i]], Tolerance));
        }
    }

    TEST(NvClothSystem, FactoryCooker_RemoveStaticTrianglesEmptyMesh_ReturnsEmptyData)
    {
        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::RemoveStaticTriangles({}, {}, simplifiedVertices, simplifiedIndices, remappedVertices);

        EXPECT_TRUE(simplifiedVertices.empty());
        EXPECT_TRUE(simplifiedIndices.empty());
        EXPECT_TRUE(remappedVertices.empty());
    }

    TEST(NvClothSystem, FactoryCooker_RemoveStaticTrianglesWithOneStaticTriangle_RemovesAllVerticesAndIndices)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f),
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 0.0f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2 }};

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::RemoveStaticTriangles(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices);

        EXPECT_TRUE(simplifiedVertices.empty());
        EXPECT_TRUE(simplifiedIndices.empty());
        EXPECT_EQ(remappedVertices.size(), vertices.size());
        for (const auto& remappedVertex : remappedVertices)
        {
            EXPECT_LT(remappedVertex, 0); // Remapping must be negative, meaning vertex has been removed.
        }
    }

    TEST(NvClothSystem, FactoryCooker_RemoveStaticTrianglesWithStaticTriangles_StaticTriangleAndVerticesAreRemoved)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f), // This static vertex will be removed
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 0.0f),  // This static vertex will be removed
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 0.0f), // This static vertex will be removed

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2, 3, 4, 5 }}; // First triangle from the triplet 0,1,2 uses all static vertices and will be removed
        const size_t expectedVerticesSizeAfterSimplification = vertices.size() - 3;
        const size_t expectedIndicesSizeAfterSimplification = indices.size() - 3; // 1 triangles less is 3 indices less.

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::RemoveStaticTriangles(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices);

        ASSERT_EQ(simplifiedVertices.size(), expectedVerticesSizeAfterSimplification);
        ASSERT_EQ(simplifiedIndices.size(), expectedIndicesSizeAfterSimplification);
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            // The first 3 vertices should have been removed, so the remapping should be negative
            if (i < 3)
            {
                EXPECT_LT(remappedVertices[i], 0);
            }
            else
            {
                EXPECT_GE(remappedVertices[i], 0);
                EXPECT_LT(remappedVertices[i], simplifiedVertices.size());
                EXPECT_THAT(simplifiedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
            }
        }

        for (size_t i = 0; i < simplifiedIndices.size(); ++i)
        {
            EXPECT_GE(simplifiedIndices[i], 0);
            EXPECT_LT(simplifiedIndices[i], simplifiedVertices.size());
        }

        for (size_t i = 0; i < indices.size(); ++i)
        {
            int remappedVertex = remappedVertices[indices[i]];
            if (remappedVertex >= 0) // If the vertex has not been removed
            {
                EXPECT_THAT(simplifiedVertices[remappedVertex], IsCloseTolerance(vertices[indices[i]], Tolerance));
            }
        }
    }

    TEST(NvClothSystem, FactoryCooker_RemoveStaticTrianglesWithStaticTrianglesSharedVertices_StaticTriangleAndVerticesAreRemoved)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f), // This static vertex will be removed
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 0.0f),  // This static vertex will remain because it's also used in the third triangle too
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 0.0f), // This static vertex will be removed

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 3, 4, 5, 0, 1, 2, 3, 1, 5 }}; // Second triangle from the triplet 0,1,2 uses all static vertices and will be removed
        const size_t expectedVerticesSizeAfterSimplification = vertices.size() - 2;
        const size_t expectedIndicesSizeAfterSimplification = indices.size() - 3; // 1 triangles less is 3 indices less.

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::RemoveStaticTriangles(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices);

        ASSERT_EQ(simplifiedVertices.size(), expectedVerticesSizeAfterSimplification);
        ASSERT_EQ(simplifiedIndices.size(), expectedIndicesSizeAfterSimplification);
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            // The first and third vertex should have been removed, so the remapping should be negative.
            if (i == 0 || i == 2)
            {
                EXPECT_LT(remappedVertices[i], 0);
            }
            else
            {
                EXPECT_GE(remappedVertices[i], 0);
                EXPECT_LT(remappedVertices[i], simplifiedVertices.size());
                EXPECT_THAT(simplifiedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
            }
        }

        for (size_t i = 0; i < simplifiedIndices.size(); ++i)
        {
            EXPECT_GE(simplifiedIndices[i], 0);
            EXPECT_LT(simplifiedIndices[i], simplifiedVertices.size());
        }

        for (size_t i = 0; i < indices.size(); ++i)
        {
            int remappedVertex = remappedVertices[indices[i]];
            if (remappedVertex >= 0) // If the vertex has not been removed
            {
                EXPECT_THAT(simplifiedVertices[remappedVertex], IsCloseTolerance(vertices[indices[i]], Tolerance));
            }
        }
    }

    TEST(NvClothSystem, FactoryCooker_RemoveStaticTrianglesWithNonStaticTriangles_ResultIsTheSame)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = {{
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f),
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 1.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 1.0f),

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f)
        }};
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 0, 1, 2, 3, 4, 5 }};

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        NvCloth::Internal::RemoveStaticTriangles(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices);

        // The result after calling RemoveStaticTriangles is expected to have the same size.
        // The vertices will be reordered though due to the processing during simplification.
        ASSERT_EQ(simplifiedVertices.size(), vertices.size());
        ASSERT_EQ(simplifiedIndices.size(), indices.size());
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            EXPECT_GE(remappedVertices[i], 0);
            EXPECT_LT(remappedVertices[i], simplifiedVertices.size());
            EXPECT_THAT(simplifiedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
        }

        for (size_t i = 0; i < simplifiedIndices.size(); ++i)
        {
            EXPECT_GE(simplifiedIndices[i], 0);
            EXPECT_LT(simplifiedIndices[i], simplifiedVertices.size());
            EXPECT_EQ(simplifiedIndices[i], remappedVertices[indices[i]]);
            EXPECT_THAT(simplifiedVertices[simplifiedIndices[i]], IsCloseTolerance(vertices[indices[i]], Tolerance));
        }
    }

    TEST(NvClothSystem, FactoryCooker_SimplifiyMeshWithDuplicatedVerticesAndStaticTriangles_DuplicatedVerticesAndStaticTrianglesAreRemoved)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = { {
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f), // This static vertex will be removed
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 0.0f),  // This static vertex will remain because it's also used in the third triangle too
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 0.0f), // This static vertex will be removed

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f),

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f), // Duplicated vertex
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f) // Duplicated vertex
        } };
        const AZStd::vector<NvCloth::SimIndexType> indices = {{ 3, 4, 5, 0, 1, 2, 6, 1, 7 }}; // Second triangle from the triplet 0,1,2 uses all static vertices and will be removed
        const size_t expectedVerticesSizeAfterSimplification = vertices.size() - 4;
        const size_t expectedIndicesSizeAfterSimplification = indices.size() - 3; // 1 triangles less is 3 indices less.
        const bool removeStaticTriangles = true;

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        AZ::Interface<NvCloth::IFabricCooker>::Get()->SimplifyMesh(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices, removeStaticTriangles);

        ASSERT_EQ(simplifiedVertices.size(), expectedVerticesSizeAfterSimplification);
        ASSERT_EQ(simplifiedIndices.size(), expectedIndicesSizeAfterSimplification);
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            // The first and third vertex should have been removed, so the remapping should be negative.
            if (i == 0 || i == 2)
            {
                EXPECT_LT(remappedVertices[i], 0);
            }
            else
            {
                EXPECT_GE(remappedVertices[i], 0);
                EXPECT_LT(remappedVertices[i], simplifiedVertices.size());
                EXPECT_THAT(simplifiedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
            }
        }

        for (size_t i = 0; i < simplifiedIndices.size(); ++i)
        {
            EXPECT_GE(simplifiedIndices[i], 0);
            EXPECT_LT(simplifiedIndices[i], simplifiedVertices.size());
        }

        for (size_t i = 0; i < indices.size(); ++i)
        {
            int remappedVertex = remappedVertices[indices[i]];
            if (remappedVertex >= 0) // If the vertex has not been removed
            {
                EXPECT_THAT(simplifiedVertices[remappedVertex], IsCloseTolerance(vertices[indices[i]], Tolerance));
            }
        }
    }

    TEST(NvClothSystem, FactoryCooker_SimplifiyMeshWithoutRemovingStaticTriangles_DuplicatedVerticesRemovedAndStaticTrianglesRemain)
    {
        const AZStd::vector<NvCloth::SimParticleFormat> vertices = { {
            NvCloth::SimParticleFormat(-1.0f, 1.0f, 0.0f, 0.0f), // This static vertex will remain because we won't remove static triangles
            NvCloth::SimParticleFormat(1.0f, 1.0f, 0.0f, 0.0f),  // This static vertex will remain because it's also used in the third triangle too
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 0.0f, 0.0f), // This static vertex will remain because we won't remove static triangles

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f),
            NvCloth::SimParticleFormat(1.0f,-1.0f, 1.0f, 0.0f),
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f),

            NvCloth::SimParticleFormat(1.0f, 1.0f, 1.0f, 1.0f), // Duplicated vertex
            NvCloth::SimParticleFormat(-1.0f,-1.0f, 1.0f, 1.0f) // Duplicated vertex
        } };
        const AZStd::vector<NvCloth::SimIndexType> indices = { { 3, 4, 5, 0, 1, 2, 6, 1, 7 } }; // Second triangle from the triplet 0,1,2 uses all static vertices and will be removed
        const size_t expectedVerticesSizeAfterSimplification = vertices.size() - 2;
        const size_t expectedIndicesSizeAfterSimplification = indices.size();
        const bool removeStaticTriangles = false;

        AZStd::vector<NvCloth::SimParticleFormat> simplifiedVertices;
        AZStd::vector<NvCloth::SimIndexType> simplifiedIndices;
        AZStd::vector<int> remappedVertices;
        AZ::Interface<NvCloth::IFabricCooker>::Get()->SimplifyMesh(vertices, indices, simplifiedVertices, simplifiedIndices, remappedVertices, removeStaticTriangles);

        ASSERT_EQ(simplifiedVertices.size(), expectedVerticesSizeAfterSimplification);
        ASSERT_EQ(simplifiedIndices.size(), expectedIndicesSizeAfterSimplification);
        ASSERT_EQ(remappedVertices.size(), vertices.size());

        for (size_t i = 0; i < remappedVertices.size(); ++i)
        {
            EXPECT_GE(remappedVertices[i], 0);
            EXPECT_LT(remappedVertices[i], simplifiedVertices.size());
            EXPECT_THAT(simplifiedVertices[remappedVertices[i]], IsCloseTolerance(vertices[i], Tolerance));
        }

        for (size_t i = 0; i < simplifiedIndices.size(); ++i)
        {
            EXPECT_GE(simplifiedIndices[i], 0);
            EXPECT_LT(simplifiedIndices[i], simplifiedVertices.size());
            EXPECT_EQ(simplifiedIndices[i], remappedVertices[indices[i]]);
            EXPECT_THAT(simplifiedVertices[simplifiedIndices[i]], IsCloseTolerance(vertices[indices[i]], Tolerance));
        }
    }

    namespace
    {
        const NvCloth::FabricCookedDataCache& GetCookerCache()
        {
            auto* fabricCooker = azdynamic_cast<NvCloth::FabricCooker*>(AZ::Interface<NvCloth::IFabricCooker>::Get());
            AZ_Assert(fabricCooker, "The registered fabric cooker is not the expected type");
            return fabricCooker->GetCookedDataCache();
        }

        const NvCloth::SimplifiedMeshCache& GetCookerSimplifiedMeshCache()
        {
            auto* fabricCooker = azdynamic_cast<NvCloth::FabricCooker*>(AZ::Interface<NvCloth::IFabricCooker>::Get());
            AZ_Assert(fabricCooker, "The registered fabric cooker is not the expected type");
            return fabricCooker->GetSimplifiedMeshCache();
        }

        NvCloth::SimplifiedMesh Simplify(const TriangleInput& mesh, bool removeStaticTriangles)
        {
            NvCloth::SimplifiedMesh result;
            AZ::Interface<NvCloth::IFabricCooker>::Get()->SimplifyMesh(
                mesh.m_vertices, mesh.m_indices,
                result.m_simplifiedParticles, result.m_simplifiedIndices, result.m_remappedVertices, removeStaticTriangles);
            return result;
        }

        // Simplifies without using the cache
        NvCloth::SimplifiedMesh ExpectedSimplify(const TriangleInput& mesh, bool removeStaticTriangles)
        {
            NvCloth::SimplifiedMesh result;
            NvCloth::Internal::Simplify(
                mesh.m_vertices, mesh.m_indices,
                result.m_simplifiedParticles, result.m_simplifiedIndices, result.m_remappedVertices, removeStaticTriangles);
            return result;
        }

        void ExpectSameResult(const NvCloth::SimplifiedMesh& lhs, const NvCloth::SimplifiedMesh& rhs)
        {
            EXPECT_EQ(lhs.m_simplifiedParticles, rhs.m_simplifiedParticles);
            EXPECT_EQ(lhs.m_simplifiedIndices, rhs.m_simplifiedIndices);
            EXPECT_EQ(lhs.m_remappedVertices, rhs.m_remappedVertices);
        }

        NvCloth::FabricCookedData CreateCookedDataForCache(float firstPosition)
        {
            NvCloth::FabricCookedData cookedData;
            cookedData.m_id = NvCloth::FabricId(1); // Same id in all of them, it must not be used to match
            cookedData.m_particles = {
                NvCloth::SimParticleFormat(firstPosition, 0.0f, 0.0f, 1.0f),
                NvCloth::SimParticleFormat(1.0f, 0.0f, 0.0f, 1.0f),
                NvCloth::SimParticleFormat(0.0f, 1.0f, 0.0f, 1.0f)
            };
            cookedData.m_indices = { 0, 1, 2 };
            cookedData.m_gravity = AZ::Vector3(0.0f, 0.0f, -9.81f);
            cookedData.m_useGeodesicTether = true;
            cookedData.m_internalData.m_numParticles = 3;
            return cookedData;
        }

        NvCloth::FabricCookedDataCache::CookedDataPtr FindInCache(
            NvCloth::FabricCookedDataCache& cache, const NvCloth::FabricCookedData& cookedData)
        {
            return cache.Find(cookedData.m_particles, cookedData.m_indices, cookedData.m_gravity, cookedData.m_useGeodesicTether);
        }
    } // namespace

    TEST(NvClothSystem, FabricCookedDataCache_FindWithSameInputs_ReturnsStoredData)
    {
        NvCloth::FabricCookedDataCache cache;
        const NvCloth::FabricCookedData cookedData = CreateCookedDataForCache(0.0f);
        EXPECT_EQ(FindInCache(cache, cookedData), nullptr);

        cache.Add(cookedData, 1024 * 1024);
        cache.Add(cookedData, 1024 * 1024); // Adding the same inputs again doesn't duplicate the entry

        EXPECT_EQ(cache.GetCount(), 1);
        EXPECT_EQ(cache.GetMemoryUsed(), NvCloth::FabricCookedDataCache::CalculateMemory(cookedData));
        const auto found = FindInCache(cache, cookedData);
        ASSERT_NE(found, nullptr);
        ExpectEq(*found, cookedData);

        cache.Clear();
        EXPECT_EQ(cache.GetCount(), 0);
        EXPECT_EQ(cache.GetMemoryUsed(), 0);
        EXPECT_EQ(FindInCache(cache, cookedData), nullptr);
    }

    TEST(NvClothSystem, FabricCookedDataCache_FindWithAnyInputDifferent_ReturnsNothing)
    {
        NvCloth::FabricCookedDataCache cache;
        const NvCloth::FabricCookedData cookedData = CreateCookedDataForCache(0.0f);
        cache.Add(cookedData, 1024 * 1024);

        NvCloth::FabricCookedData differentPosition = cookedData;
        differentPosition.m_particles[2].SetY(1.0f + AZ::Constants::FloatEpsilon); // Smallest change possible
        EXPECT_EQ(FindInCache(cache, differentPosition), nullptr);

        NvCloth::FabricCookedData differentInverseMass = cookedData;
        differentInverseMass.m_particles[1].SetW(0.0f);
        EXPECT_EQ(FindInCache(cache, differentInverseMass), nullptr);

        NvCloth::FabricCookedData differentIndices = cookedData;
        differentIndices.m_indices = { 0, 2, 1 };
        EXPECT_EQ(FindInCache(cache, differentIndices), nullptr);

        NvCloth::FabricCookedData moreParticles = cookedData;
        moreParticles.m_particles.push_back(NvCloth::SimParticleFormat::CreateZero());
        EXPECT_EQ(FindInCache(cache, moreParticles), nullptr);

        NvCloth::FabricCookedData differentGravity = cookedData;
        differentGravity.m_gravity.SetZ(-9.8f);
        EXPECT_EQ(FindInCache(cache, differentGravity), nullptr);

        NvCloth::FabricCookedData differentTether = cookedData;
        differentTether.m_useGeodesicTether = false;
        EXPECT_EQ(FindInCache(cache, differentTether), nullptr);

        EXPECT_NE(FindInCache(cache, cookedData), nullptr);
    }

    TEST(NvClothSystem, FabricCookedDataCache_AddOverBudget_DropsLeastRecentlyUsed)
    {
        const NvCloth::FabricCookedData cookedDataA = CreateCookedDataForCache(0.1f);
        const NvCloth::FabricCookedData cookedDataB = CreateCookedDataForCache(0.2f);
        const NvCloth::FabricCookedData cookedDataC = CreateCookedDataForCache(0.3f);
        const size_t entryMemory = NvCloth::FabricCookedDataCache::CalculateMemory(cookedDataA);
        const size_t budget = 2 * entryMemory;

        NvCloth::FabricCookedDataCache cache;
        cache.Add(cookedDataA, budget);
        cache.Add(cookedDataB, budget);
        const auto heldA = FindInCache(cache, cookedDataA); // A is now more recently used than B
        ASSERT_NE(heldA, nullptr);
        cache.Add(cookedDataC, budget);

        EXPECT_EQ(cache.GetCount(), 2);
        EXPECT_EQ(cache.GetMemoryUsed(), budget);
        EXPECT_NE(FindInCache(cache, cookedDataA), nullptr);
        EXPECT_EQ(FindInCache(cache, cookedDataB), nullptr);
        EXPECT_NE(FindInCache(cache, cookedDataC), nullptr);

        // Something larger than the budget is not stored and doesn't drop the others
        cache.Add(cookedDataB, entryMemory - 1);
        EXPECT_EQ(cache.GetCount(), 2);

        // Data already returned stays valid after it's dropped from the cache
        cache.Clear();
        ExpectEq(*heldA, cookedDataA);
    }

    TEST(NvClothSystem, FactoryCooker_CookFabricTwiceWithSameMesh_ReusesCookedData)
    {
        const TriangleInput plane = CreatePlane(1.37f, 2.11f, 7, 6);
        auto* fabricCooker = AZ::Interface<NvCloth::IFabricCooker>::Get();
        const NvCloth::FabricCookedDataCache& cache = GetCookerCache();
        const size_t initialHits = cache.GetHitCount();

        const auto cookedData1 = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        EXPECT_EQ(cache.GetHitCount(), initialHits);
        const auto cookedData2 = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        EXPECT_EQ(cache.GetHitCount(), initialHits + 1);

        ASSERT_TRUE(cookedData1.has_value());
        ASSERT_TRUE(cookedData2.has_value());
        EXPECT_EQ(cookedData1->m_id, cookedData2->m_id);
        ExpectEq(*cookedData1, *cookedData2);
    }

    TEST(NvClothSystem, FactoryCooker_CookFabricWithModifiedMesh_CooksAgain)
    {
        const TriangleInput plane = CreatePlane(1.59f, 2.23f, 7, 6);
        AZStd::vector<NvCloth::SimParticleFormat> modifiedVertices = plane.m_vertices;
        modifiedVertices.back().SetW(0.0f); // Only one particle that could move is now static
        auto* fabricCooker = AZ::Interface<NvCloth::IFabricCooker>::Get();
        const NvCloth::FabricCookedDataCache& cache = GetCookerCache();
        const size_t initialHits = cache.GetHitCount();

        const auto cookedData = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        const auto modifiedCookedData = fabricCooker->CookFabric(modifiedVertices, plane.m_indices);
        EXPECT_EQ(cache.GetHitCount(), initialHits);

        ASSERT_TRUE(cookedData.has_value());
        ASSERT_TRUE(modifiedCookedData.has_value());
        EXPECT_NE(cookedData->m_id, modifiedCookedData->m_id);
        const auto expectedCookedData =
            NvCloth::Internal::Cook(modifiedVertices, plane.m_indices, AZ::Vector3(0.0f, 0.0f, -9.81f), true);
        ASSERT_TRUE(expectedCookedData.has_value());
        ExpectEq(*modifiedCookedData, *expectedCookedData);
    }

    TEST(NvClothSystem, FactoryCooker_SimplifyMeshTwiceWithSameMesh_ReusesResult)
    {
        const TriangleInput plane = CreatePlane(1.41f, 2.13f, 7, 6);
        const size_t initialHits = GetCookerSimplifiedMeshCache().GetHitCount();

        const NvCloth::SimplifiedMesh first = Simplify(plane, true);
        EXPECT_EQ(GetCookerSimplifiedMeshCache().GetHitCount(), initialHits);
        const NvCloth::SimplifiedMesh second = Simplify(plane, true);
        EXPECT_EQ(GetCookerSimplifiedMeshCache().GetHitCount(), initialHits + 1);

        EXPECT_FALSE(first.m_simplifiedParticles.empty());
        ExpectSameResult(first, ExpectedSimplify(plane, true));
        ExpectSameResult(second, first);
    }

    TEST(NvClothSystem, FactoryCooker_SimplifyMeshWithAnyInputDifferent_SimplifiesAgain)
    {
        TriangleInput plane = CreatePlane(1.43f, 2.17f, 7, 6);
        // One fully static triangle, so removing static triangles or not gives a different result
        for (size_t i = 0; i < 3; ++i)
        {
            plane.m_vertices[plane.m_indices[i]].SetW(0.0f);
        }
        TriangleInput otherVertices = plane;
        otherVertices.m_vertices.back().SetW(0.5f);
        TriangleInput otherIndices = plane;
        otherIndices.m_indices.resize(otherIndices.m_indices.size() - 3);
        const size_t initialHits = GetCookerSimplifiedMeshCache().GetHitCount();

        ExpectSameResult(Simplify(plane, true), ExpectedSimplify(plane, true));
        ExpectSameResult(Simplify(plane, false), ExpectedSimplify(plane, false));
        ExpectSameResult(Simplify(otherVertices, true), ExpectedSimplify(otherVertices, true));
        ExpectSameResult(Simplify(otherIndices, true), ExpectedSimplify(otherIndices, true));

        EXPECT_EQ(GetCookerSimplifiedMeshCache().GetHitCount(), initialHits);
        EXPECT_NE(Simplify(plane, true).m_simplifiedIndices.size(), Simplify(plane, false).m_simplifiedIndices.size());
    }

    TEST(NvClothSystem, FactoryCooker_ClothsFromReusedCookedData_KeepTheirOwnState)
    {
        const TriangleInput plane = CreatePlane(1.71f, 2.37f, 5, 5);
        auto* fabricCooker = AZ::Interface<NvCloth::IFabricCooker>::Get();
        auto* clothSystem = AZ::Interface<NvCloth::IClothSystem>::Get();

        const auto cookedData1 = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        const auto cookedData2 = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        ASSERT_TRUE(cookedData1.has_value() && cookedData2.has_value());
        NvCloth::ICloth* cloth1 = clothSystem->CreateCloth(plane.m_vertices, *cookedData1);
        NvCloth::ICloth* cloth2 = clothSystem->CreateCloth(plane.m_vertices, *cookedData2);
        ASSERT_NE(cloth1, nullptr);
        ASSERT_NE(cloth2, nullptr);
        EXPECT_NE(cloth1->GetId(), cloth2->GetId());

        AZStd::vector<NvCloth::SimParticleFormat> movedParticles = plane.m_vertices;
        for (auto& particle : movedParticles)
        {
            particle.Set(particle.GetX() + 5.0f, particle.GetY(), particle.GetZ(), 0.0f);
        }
        cloth1->SetParticles(movedParticles);

        EXPECT_THAT(cloth1->GetParticles(), ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), movedParticles));
        EXPECT_THAT(cloth2->GetParticles(), ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), plane.m_vertices));

        // Destroying one cloth leaves the other and the cached data usable
        clothSystem->DestroyCloth(cloth1);
        EXPECT_THAT(cloth2->GetParticles(), ::testing::Pointwise(ContainerIsCloseTolerance(Tolerance), plane.m_vertices));
        clothSystem->DestroyCloth(cloth2);
        const auto cookedData3 = fabricCooker->CookFabric(plane.m_vertices, plane.m_indices);
        ASSERT_TRUE(cookedData3.has_value());
        ExpectEq(*cookedData3, *cookedData1);
    }

    TEST(NvClothSystem, FactoryCooker_CookFabricFromSeveralThreads_EachGetsItsOwnFabric)
    {
        constexpr size_t NumThreads = 4;
        constexpr size_t NumMeshes = 3;
        constexpr size_t NumIterations = 20;

        AZStd::array<TriangleInput, NumMeshes> planes;
        AZStd::array<AZStd::optional<NvCloth::FabricCookedData>, NumMeshes> expected;
        for (size_t i = 0; i < NumMeshes; ++i)
        {
            planes[i] = CreatePlane(3.0f + i, 1.13f, 5, 5);
            expected[i] = NvCloth::Internal::Cook(planes[i].m_vertices, planes[i].m_indices, AZ::Vector3(0.0f, 0.0f, -9.81f), true);
            ASSERT_TRUE(expected[i].has_value());
        }

        AZStd::atomic_int mismatches{ 0 };
        AZStd::vector<AZStd::thread> threads;
        for (size_t threadIndex = 0; threadIndex < NumThreads; ++threadIndex)
        {
            threads.emplace_back(
                [&, threadIndex]()
                {
                    for (size_t i = 0; i < NumIterations; ++i)
                    {
                        const size_t mesh = (threadIndex + i) % NumMeshes;
                        const auto cookedData = AZ::Interface<NvCloth::IFabricCooker>::Get()->CookFabric(
                            planes[mesh].m_vertices, planes[mesh].m_indices);
                        if (!cookedData || cookedData->m_id != expected[mesh]->m_id ||
                            cookedData->m_internalData.m_restValues != expected[mesh]->m_internalData.m_restValues)
                        {
                            ++mismatches;
                        }
                    }
                });
        }
        for (auto& thread : threads)
        {
            thread.join();
        }
        EXPECT_EQ(mismatches, 0);
    }
} // namespace UnitTest
