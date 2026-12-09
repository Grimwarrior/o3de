/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <AtomToolsFramework/Document/AtomToolsDocumentSystem.h>
#include <AtomToolsFramework/EntityPreviewViewport/EntityPreviewViewportSettingsSystem.h>
#include <AzCore/Component/Component.h>
#include <AzToolsFramework/API/ToolsApplicationAPI.h>
#include <AzToolsFramework/ActionManager/ActionManagerRegistrationNotificationBus.h>

namespace MaterialEditor
{
    class MaterialEditorPaneWindow;

    //! Hosts the Material Editor as an Editor view pane; keep in sync with MaterialEditorApplication::StartCommon.
    class MaterialEditorEditorSystemComponent
        : public AZ::Component
        , private AzToolsFramework::EditorEvents::Bus::Handler
        , private AzToolsFramework::ActionManagerRegistrationNotificationBus::Handler
    {
    public:
        AZ_COMPONENT(MaterialEditorEditorSystemComponent, "{B7D3A9E1-5C24-4F6B-8A0E-2D91C4F7B815}");

        static void Reflect(AZ::ReflectContext* context);
        static void GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided);
        static void GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible);
        static void GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required);

        //! Bus address of the pane's document, viewport and window systems; the same id the standalone tool uses.
        static const AZ::Crc32 ToolId;

        //! Keyboard shortcuts pressed inside the pane are routed through this action context.
        static constexpr AZStd::string_view ActionContextIdentifier = "o3de.context.editor.materialeditor";

        //! The default constructed pane window looks the component up here; null outside Activate/Deactivate.
        static MaterialEditorEditorSystemComponent* GetInstance();

        MaterialEditorEditorSystemComponent();
        ~MaterialEditorEditorSystemComponent() override;

        //! Creates the tool systems on first use, so Editor sessions that never open the pane pay nothing.
        void EnsureSystemsInitialized();

        //! Called by the pane window on construction and destruction.
        void SetPaneWindow(MaterialEditorPaneWindow* paneWindow);

        //! Writes the settings registry to the standalone tool's settings file, leaving out the pane-only overrides.
        void SaveSettings();

    private:
        MaterialEditorEditorSystemComponent(const MaterialEditorEditorSystemComponent&) = delete;
        MaterialEditorEditorSystemComponent& operator=(const MaterialEditorEditorSystemComponent&) = delete;

        // AZ::Component overrides...
        void Activate() override;
        void Deactivate() override;

        // AzToolsFramework::EditorEvents::Bus::Handler overrides...
        void NotifyRegisterViews() override;

        // AzToolsFramework::ActionManagerRegistrationNotificationBus::Handler overrides...
        void OnActionContextRegistrationHook() override;

        //! Saves settings and destroys the tool systems. Safe to call repeatedly.
        void ReleaseSystems();

        //! Reads the standalone tool's settings file, so both share viewport presets, recent files and options.
        void LoadSettings();

        AZStd::unique_ptr<AtomToolsFramework::AtomToolsDocumentSystem> m_documentSystem;
        AZStd::unique_ptr<AtomToolsFramework::EntityPreviewViewportSettingsSystem> m_viewportSettingsSystem;

        //! The standalone window layout as found in the settings file, written back untouched.
        AZStd::string m_standaloneWindowState;
        bool m_hasStandaloneWindowState = false;

        //! Not owned. Valid only while the pane is open.
        MaterialEditorPaneWindow* m_paneWindow = nullptr;

        static MaterialEditorEditorSystemComponent* s_instance;
    };
} // namespace MaterialEditor
