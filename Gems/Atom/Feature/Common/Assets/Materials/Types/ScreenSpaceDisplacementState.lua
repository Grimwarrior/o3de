--------------------------------------------------------------------------------------
--
-- Copyright (c) Contributors to the Open 3D Engine Project.
-- For complete copyright and license terms please see the LICENSE at the root of this distribution.
--
-- SPDX-License-Identifier: Apache-2.0 OR MIT
--
--
--
----------------------------------------------------------------------------------------------------

-- Screen space displacement: the material pipeline only draws the height shader ("ssdHeight") for materials that set
-- the internal "hasScreenSpaceDisplacement" property, so surfaces without it cost nothing in the height pass.

function GetMaterialPropertyDependencies()
    return {"enable", "textureMap"}
end

function GetShaderOptionDependencies()
    return {"o_ssd_useHeightmap"}
end

function Process(context)
    local enable = context:GetMaterialPropertyValue_bool("enable")
    local textureMap = context:GetMaterialPropertyValue_Image("textureMap")

    context:SetShaderOptionValue_bool("o_ssd_useHeightmap", enable and textureMap ~= nil)
    context:SetInternalMaterialPropertyValue_bool("hasScreenSpaceDisplacement", enable)
end

function ProcessEditor(context)
    local enable = context:GetMaterialPropertyValue_bool("enable")
    local textureMap = context:GetMaterialPropertyValue_Image("textureMap")

    local visibility = MaterialPropertyVisibility_Enabled
    if not enable then
        visibility = MaterialPropertyVisibility_Disabled
    end

    context:SetMaterialPropertyVisibility("textureMap", visibility)
    context:SetMaterialPropertyVisibility("heightOffset", visibility)
    context:SetMaterialPropertyVisibility("quality", visibility)
    context:SetMaterialPropertyVisibility("shadowStrength", visibility)
    context:SetMaterialPropertyVisibility("shadowLength", visibility)
    context:SetMaterialPropertyVisibility("slopeShading", visibility)

    local mapVisibility = visibility
    if textureMap == nil then
        mapVisibility = MaterialPropertyVisibility_Hidden
    end
    context:SetMaterialPropertyVisibility("textureMapUv", mapVisibility)
    context:SetMaterialPropertyVisibility("heightScale", mapVisibility)
    context:SetMaterialPropertyVisibility("smoothing", mapVisibility)
end
