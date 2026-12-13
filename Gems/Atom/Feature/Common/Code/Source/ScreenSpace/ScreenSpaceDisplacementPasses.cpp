/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <ScreenSpace/ScreenSpaceDisplacementPasses.h>

#include <Atom/Feature/Decals/DecalFeatureProcessorInterface.h>
#include <Atom/RPI.Public/Image/StreamingImage.h>
#include <Atom/RPI.Public/RenderPipeline.h>
#include <Atom/RPI.Public/Scene.h>
#include <Atom/RPI.Public/Shader/ShaderResourceGroup.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/std/string/conversions.h>

namespace AZ
{
    namespace Render
    {
        AZ_CVAR(bool, r_ssdEnable, true, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: shifts the lit image by the height that materials (Screen Space Displacement group) "
            "and decals (Height Scale / Height Offset) write.");
        AZ_CVAR(bool, r_ssdDecals, true, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: whether decals add their heights.");
        AZ_CVAR(float, r_ssdMaxHeight, 0.25f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: largest height in meters, up or down. Bounds the search; larger heights are clamped.");
        AZ_CVAR(uint32_t, r_ssdMaxSteps, 32, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: search steps per pixel. Fewer is faster; too few steps make steep relief stair-step.");
        AZ_CVAR(float, r_ssdShadowStrength, 0.35f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: contact shadow darkening, 0 (off) to 1.");
        AZ_CVAR(float, r_ssdShadowLength, 0.3f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: contact shadow ray length in meters, toward the main directional light.");
        AZ_CVAR(uint32_t, r_ssdShadowSteps, 24, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: contact shadow ray steps.");
        AZ_CVAR(float, r_ssdShadowSoftness, 0.15f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: contact shadow penumbra, in radians added to the light's angular radius. "
            "Larger values give softer shadows and fade out the shadows of small bumps.");
        AZ_CVAR(uint32_t, r_ssdSamples, 2, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: sub-pixel searches per displaced pixel (1, 2 or 4). More anti-alias the edges displacement "
            "creates, at that many times the search cost on displaced pixels.");
        AZ_CVAR(float, r_ssdSlopeShading, 0.6f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: 0..1, relights displaced pixels by their new slope toward the main directional light, so "
            "the sides of raised features shade like geometry instead of showing stretched texture.");
        AZ_CVAR(float, r_ssdSteepBlur, 0.0f, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement: optional cross-streak color filtering on steep relief, 0 (off) to 1.");
        AZ_CVAR(uint32_t, r_ssdDebug, 0, nullptr, AZ::ConsoleFunctorFlags::Null,
            "Screen space displacement debug view: 0 off, 1 tints displaced pixels by height (red up, blue down), "
            "2 shows height coverage (red) and the pixels that search for displacement (green).");

        // --- ScreenSpaceDisplacementParentPass ---

        RPI::Ptr<ScreenSpaceDisplacementParentPass> ScreenSpaceDisplacementParentPass::Create(const RPI::PassDescriptor& descriptor)
        {
            return aznew ScreenSpaceDisplacementParentPass(descriptor);
        }

        ScreenSpaceDisplacementParentPass::ScreenSpaceDisplacementParentPass(const RPI::PassDescriptor& descriptor)
            : RPI::ParentPass(descriptor)
        {
        }

        bool ScreenSpaceDisplacementParentPass::IsEnabled() const
        {
            return r_ssdEnable && RPI::ParentPass::IsEnabled();
        }

        // --- SsdHeightFinalizePass ---

        RPI::Ptr<SsdHeightFinalizePass> SsdHeightFinalizePass::Create(const RPI::PassDescriptor& descriptor)
        {
            return aznew SsdHeightFinalizePass(descriptor);
        }

        SsdHeightFinalizePass::SsdHeightFinalizePass(const RPI::PassDescriptor& descriptor)
            : RPI::ComputePass(descriptor)
        {
            m_decalHeightMapIndices.reserve(DecalFeatureProcessorInterface::MaxDecalTextureArrays);
            for (uint32_t i = 0; i < DecalFeatureProcessorInterface::MaxDecalTextureArrays; ++i)
            {
                m_decalHeightMapIndices.emplace_back(AZStd::string::format("m_decalHeightMaps%u", i).c_str());
            }
        }

        void SsdHeightFinalizePass::FrameBeginInternal(FramePrepareParams params)
        {
            if (m_shaderResourceGroup)
            {
                const DecalFeatureProcessorInterface* decalFeatureProcessor =
                    m_pipeline ? m_pipeline->GetScene()->GetFeatureProcessor<DecalFeatureProcessorInterface>() : nullptr;

                for (uint32_t i = 0; i < DecalFeatureProcessorInterface::MaxDecalTextureArrays; ++i)
                {
                    Data::Instance<RPI::Image> heightMaps;
                    if (decalFeatureProcessor)
                    {
                        heightMaps = decalFeatureProcessor->GetDecalHeightMapArray(i);
                    }
                    m_shaderResourceGroup->SetImage(m_decalHeightMapIndices[i], heightMaps);
                }

                m_shaderResourceGroup->SetConstant(m_maxHeightIndex, AZStd::max(static_cast<float>(r_ssdMaxHeight), 0.001f));
                const uint32_t enableDecals = (r_ssdDecals && decalFeatureProcessor) ? 1 : 0;
                m_shaderResourceGroup->SetConstant(m_enableDecalsIndex, enableDecals);
            }

            RPI::ComputePass::FrameBeginInternal(params);
        }

        // --- SsdCompositePass ---

        RPI::Ptr<SsdCompositePass> SsdCompositePass::Create(const RPI::PassDescriptor& descriptor)
        {
            return aznew SsdCompositePass(descriptor);
        }

        SsdCompositePass::SsdCompositePass(const RPI::PassDescriptor& descriptor)
            : RPI::FullscreenTrianglePass(descriptor)
        {
        }

        void SsdCompositePass::FrameBeginInternal(FramePrepareParams params)
        {
            if (m_shaderResourceGroup)
            {
                const float maxHeight = AZStd::max(static_cast<float>(r_ssdMaxHeight), 0.001f);
                const uint32_t maxSteps = AZStd::clamp(static_cast<uint32_t>(r_ssdMaxSteps), 2u, 256u);
                const float shadowStrength = AZStd::clamp(static_cast<float>(r_ssdShadowStrength), 0.0f, 1.0f);
                const float shadowLength = AZStd::max(static_cast<float>(r_ssdShadowLength), 0.0f);
                const uint32_t shadowSteps = AZStd::min(static_cast<uint32_t>(r_ssdShadowSteps), 64u);
                const uint32_t debugMode = static_cast<uint32_t>(r_ssdDebug);
                const float shadowSoftness = AZStd::clamp(static_cast<float>(r_ssdShadowSoftness), 0.0f, 1.0f);
                const uint32_t samples = AZStd::clamp(static_cast<uint32_t>(r_ssdSamples), 1u, 4u);
                const float slopeShading = AZStd::clamp(static_cast<float>(r_ssdSlopeShading), 0.0f, 1.0f);

                m_shaderResourceGroup->SetConstant(m_maxHeightIndex, maxHeight);
                m_shaderResourceGroup->SetConstant(m_maxStepsIndex, maxSteps);
                m_shaderResourceGroup->SetConstant(m_shadowStrengthIndex, shadowStrength);
                m_shaderResourceGroup->SetConstant(m_shadowLengthIndex, shadowLength);
                m_shaderResourceGroup->SetConstant(m_shadowStepsIndex, shadowSteps);
                m_shaderResourceGroup->SetConstant(m_shadowSoftnessIndex, shadowSoftness);
                m_shaderResourceGroup->SetConstant(m_samplesIndex, samples);
                m_shaderResourceGroup->SetConstant(m_steepBlurIndex, AZStd::clamp(static_cast<float>(r_ssdSteepBlur), 0.0f, 1.0f));
                m_shaderResourceGroup->SetConstant(m_slopeShadingIndex, slopeShading);
                m_shaderResourceGroup->SetConstant(m_debugModeIndex, debugMode);
            }

            RPI::FullscreenTrianglePass::FrameBeginInternal(params);
        }
    } // namespace Render
} // namespace AZ
