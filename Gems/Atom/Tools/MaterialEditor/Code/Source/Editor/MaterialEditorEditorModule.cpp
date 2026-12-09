/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Module/Module.h>
#include <Editor/MaterialEditorEditorSystemComponent.h>

namespace MaterialEditor
{
    //! Gem module for the Editor-hosted Material Editor pane.
    class MaterialEditorEditorModule : public AZ::Module
    {
    public:
        AZ_RTTI(MaterialEditorEditorModule, "{4F0B6C52-3E8A-4C0D-9B51-7A2C1E6D9F34}", AZ::Module);
        AZ_CLASS_ALLOCATOR(MaterialEditorEditorModule, AZ::SystemAllocator);

        MaterialEditorEditorModule()
        {
            // The standalone tools load Tools gems too, and the Material Editor application reflects MaterialDocument itself,
            // so register nothing outside the Editor.
            AZ::ApplicationTypeQuery appType;
            AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::QueryApplicationType, appType);
            m_isEditor = appType.IsEditor();

            if (m_isEditor)
            {
                m_descriptors.insert(m_descriptors.end(), { MaterialEditorEditorSystemComponent::CreateDescriptor() });
            }
        }

        AZ::ComponentTypeList GetRequiredSystemComponents() const override
        {
            return m_isEditor ? AZ::ComponentTypeList{ azrtti_typeid<MaterialEditorEditorSystemComponent>() }
                              : AZ::ComponentTypeList{};
        }

    private:
        bool m_isEditor = false;
    };
} // namespace MaterialEditor

#if defined(O3DE_GEM_NAME)
AZ_DECLARE_MODULE_CLASS(AZ_JOIN(Gem_, O3DE_GEM_NAME), MaterialEditor::MaterialEditorEditorModule)
#else
AZ_DECLARE_MODULE_CLASS(Gem_MaterialEditor, MaterialEditor::MaterialEditorEditorModule)
#endif
