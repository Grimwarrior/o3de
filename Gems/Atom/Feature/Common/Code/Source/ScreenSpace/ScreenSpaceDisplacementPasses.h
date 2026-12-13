/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <Atom/RHI.Reflect/ShaderInputNameIndex.h>
#include <Atom/RPI.Public/Pass/ComputePass.h>
#include <Atom/RPI.Public/Pass/FullscreenTrianglePass.h>
#include <Atom/RPI.Public/Pass/ParentPass.h>

namespace AZ
{
    namespace Render
    {
        // Screen space displacement (Passes/ScreenSpaceDisplacementParent.pass): materials with "Screen Space Displacement"
        // enabled and decals with a height write a height buffer; a full screen pass then shifts the lit opaque image and
        // the depth by it and adds contact shadows. Tuned with the r_ssd* console variables.

        //! Parent of the screen space displacement passes; r_ssdEnable turns the whole effect off (the lit image then
        //! passes straight through).
        class ScreenSpaceDisplacementParentPass final
            : public RPI::ParentPass
        {
            AZ_RPI_PASS(ScreenSpaceDisplacementParentPass);

        public:
            AZ_RTTI(ScreenSpaceDisplacementParentPass, "{6E0C7D32-2F2B-4C34-9B0D-5E0A7C9C1B11}", RPI::ParentPass);
            AZ_CLASS_ALLOCATOR(ScreenSpaceDisplacementParentPass, SystemAllocator);

            static RPI::Ptr<ScreenSpaceDisplacementParentPass> Create(const RPI::PassDescriptor& descriptor);

            bool IsEnabled() const override;

        private:
            explicit ScreenSpaceDisplacementParentPass(const RPI::PassDescriptor& descriptor);
        };

        //! Adds decal heights to the height buffer, copies the depth and writes per tile maximum heights
        //! (Shaders/ScreenSpaceDisplacement/SsdHeightFinalize.azsl). Binds the decal height map arrays.
        class SsdHeightFinalizePass final
            : public RPI::ComputePass
        {
            AZ_RPI_PASS(SsdHeightFinalizePass);

        public:
            AZ_RTTI(SsdHeightFinalizePass, "{0B5C9E1A-6F37-4E0B-8C55-2A4F3E9D7C22}", RPI::ComputePass);
            AZ_CLASS_ALLOCATOR(SsdHeightFinalizePass, SystemAllocator);

            static RPI::Ptr<SsdHeightFinalizePass> Create(const RPI::PassDescriptor& descriptor);

        protected:
            void FrameBeginInternal(FramePrepareParams params) override;

        private:
            explicit SsdHeightFinalizePass(const RPI::PassDescriptor& descriptor);

            AZStd::vector<RHI::ShaderInputNameIndex> m_decalHeightMapIndices;
            RHI::ShaderInputNameIndex m_maxHeightIndex = "m_maxHeight";
            RHI::ShaderInputNameIndex m_enableDecalsIndex = "m_enableDecals";
        };

        //! Shifts the lit image and the depth by the height buffer and adds contact shadows
        //! (Shaders/ScreenSpaceDisplacement/SsdComposite.azsl).
        class SsdCompositePass final
            : public RPI::FullscreenTrianglePass
        {
            AZ_RPI_PASS(SsdCompositePass);

        public:
            AZ_RTTI(SsdCompositePass, "{9A3F1D6B-41C8-4F0E-A7B3-6D2E8C5F4A33}", RPI::FullscreenTrianglePass);
            AZ_CLASS_ALLOCATOR(SsdCompositePass, SystemAllocator);

            static RPI::Ptr<SsdCompositePass> Create(const RPI::PassDescriptor& descriptor);

        protected:
            void FrameBeginInternal(FramePrepareParams params) override;

        private:
            explicit SsdCompositePass(const RPI::PassDescriptor& descriptor);

            RHI::ShaderInputNameIndex m_maxHeightIndex = "m_maxHeight";
            RHI::ShaderInputNameIndex m_maxStepsIndex = "m_maxSteps";
            RHI::ShaderInputNameIndex m_shadowStrengthIndex = "m_shadowStrength";
            RHI::ShaderInputNameIndex m_shadowLengthIndex = "m_shadowLength";
            RHI::ShaderInputNameIndex m_shadowStepsIndex = "m_shadowSteps";
            RHI::ShaderInputNameIndex m_shadowSoftnessIndex = "m_shadowSoftness";
            RHI::ShaderInputNameIndex m_debugModeIndex = "m_debugMode";
            RHI::ShaderInputNameIndex m_samplesIndex = "m_samples";
            RHI::ShaderInputNameIndex m_steepBlurIndex = "m_steepBlur";
            RHI::ShaderInputNameIndex m_slopeShadingIndex = "m_slopeShading";
        };
    } // namespace Render
} // namespace AZ
