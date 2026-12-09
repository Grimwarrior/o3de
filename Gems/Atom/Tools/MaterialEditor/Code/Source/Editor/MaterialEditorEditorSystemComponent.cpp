/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AtomToolsFramework/Document/AtomToolsDocumentSystemRequestBus.h>
#include <AtomToolsFramework/Util/Util.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/IO/SystemFile.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Settings/SettingsRegistry.h>
#include <AzCore/Utils/Utils.h>
#include <AzToolsFramework/API/ViewPaneOptions.h>
#include <AzToolsFramework/ActionManager/Action/ActionManagerInterface.h>
#include <Document/MaterialDocument.h>
#include <Editor/MaterialEditorEditorSystemComponent.h>
#include <Editor/MaterialEditorPaneWindow.h>
#include <LyViewPaneNames.h>

#include <QWidget>

// Qt resources in static libraries must be registered from the global namespace.
static void InitMaterialEditorPaneResources()
{
    Q_INIT_RESOURCE(MaterialEditor);
    Q_INIT_RESOURCE(InspectorWidget);
    Q_INIT_RESOURCE(AtomToolsAssetBrowser);
}

namespace MaterialEditor
{
    namespace
    {
        constexpr const char* PaneName = "Material Editor (Pane)";
        constexpr const char* StandaloneWindowStateKey = "/O3DE/AtomToolsFramework/MainWindow/WindowState";
        constexpr const char* RenameViewportContextKey = "/O3DE/AtomToolsFramework/EntityPreviewViewport/RenameToDefaultViewportContext";

        AZ::IO::FixedMaxPath GetUserSettingsFilePath()
        {
            return AZ::IO::FixedMaxPath(AZ::Utils::GetProjectPath()) / "user/Registry/usersettings.materialeditor.setreg";
        }

        //! Sets the standalone window layout key to a value, or removes it.
        void SetOrRemoveWindowState(AZ::SettingsRegistryInterface& registry, bool hasValue, const AZStd::string& value)
        {
            if (hasValue)
            {
                registry.Set(StandaloneWindowStateKey, value);
            }
            else
            {
                registry.Remove(StandaloneWindowStateKey);
            }
        }
    } // namespace

    const AZ::Crc32 MaterialEditorEditorSystemComponent::ToolId = AZ_CRC_CE("MaterialEditor");

    MaterialEditorEditorSystemComponent* MaterialEditorEditorSystemComponent::s_instance = nullptr;

    MaterialEditorEditorSystemComponent* MaterialEditorEditorSystemComponent::GetInstance()
    {
        return s_instance;
    }

    void MaterialEditorEditorSystemComponent::Reflect(AZ::ReflectContext* context)
    {
        MaterialDocument::Reflect(context);

        if (auto serialize = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serialize->Class<MaterialEditorEditorSystemComponent, AZ::Component>()->Version(0);
        }
    }

    void MaterialEditorEditorSystemComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("MaterialEditorPaneService"));
    }

    void MaterialEditorEditorSystemComponent::GetIncompatibleServices(AZ::ComponentDescriptor::DependencyArrayType& incompatible)
    {
        incompatible.push_back(AZ_CRC_CE("MaterialEditorPaneService"));
    }

    void MaterialEditorEditorSystemComponent::GetRequiredServices(AZ::ComponentDescriptor::DependencyArrayType& required)
    {
        required.push_back(AZ_CRC_CE("RPISystem"));
    }

    MaterialEditorEditorSystemComponent::MaterialEditorEditorSystemComponent()
    {
        AzToolsFramework::ActionManagerRegistrationNotificationBus::Handler::BusConnect();
    }

    MaterialEditorEditorSystemComponent::~MaterialEditorEditorSystemComponent()
    {
        AzToolsFramework::ActionManagerRegistrationNotificationBus::Handler::BusDisconnect();
    }

    void MaterialEditorEditorSystemComponent::Activate()
    {
        s_instance = this;
        InitMaterialEditorPaneResources();
        AzToolsFramework::EditorEvents::Bus::Handler::BusConnect();
    }

    void MaterialEditorEditorSystemComponent::Deactivate()
    {
        AzToolsFramework::EditorEvents::Bus::Handler::BusDisconnect();
        AzToolsFramework::CloseViewPane(PaneName);
        AzToolsFramework::UnregisterViewPane(PaneName);
        ReleaseSystems();
        s_instance = nullptr;
    }

    void MaterialEditorEditorSystemComponent::NotifyRegisterViews()
    {
        AzToolsFramework::ViewPaneOptions options;
        options.paneRect = QRect(100, 100, 1280, 1024);
        options.showOnToolsToolbar = true;
        options.isPreview = true;
        options.toolbarIcon = ":/Icons/material.svg";

        AzToolsFramework::RegisterViewPane<MaterialEditorPaneWindow>(PaneName, LyViewPane::CategoryTools, options);
    }

    void MaterialEditorEditorSystemComponent::OnActionContextRegistrationHook()
    {
        if (auto actionManagerInterface = AZ::Interface<AzToolsFramework::ActionManagerInterface>::Get())
        {
            AzToolsFramework::ActionContextProperties contextProperties;
            contextProperties.m_name = "O3DE Material Editor";
            actionManagerInterface->RegisterActionContext(AZStd::string(ActionContextIdentifier), contextProperties);
        }
    }

    void MaterialEditorEditorSystemComponent::EnsureSystemsInitialized()
    {
        if (m_documentSystem)
        {
            return;
        }

        LoadSettings();

        // The level viewport owns the default viewport context, so the preview viewport must not take its name.
        AtomToolsFramework::SetSettingsValue<bool>(RenameViewportContextKey, false);

        m_documentSystem.reset(aznew AtomToolsFramework::AtomToolsDocumentSystem(ToolId));

        auto documentTypeInfo = MaterialDocument::BuildDocumentTypeInfo();
        documentTypeInfo.m_documentViewFactoryCallback =
            [this]([[maybe_unused]] const AZ::Crc32& toolId, const AZ::Uuid& documentId)
        {
            // The window only exists while the pane is open, so resolve it at call time.
            if (!m_paneWindow)
            {
                return false;
            }

            auto emptyWidget = new QWidget(m_paneWindow);
            emptyWidget->setContentsMargins(0, 0, 0, 0);
            emptyWidget->setFixedSize(0, 0);
            return m_paneWindow->AddDocumentTab(documentId, emptyWidget);
        };
        AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Event(
            ToolId, &AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Events::RegisterDocumentType, documentTypeInfo);

        m_viewportSettingsSystem.reset(aznew AtomToolsFramework::EntityPreviewViewportSettingsSystem(ToolId));
    }

    void MaterialEditorEditorSystemComponent::SetPaneWindow(MaterialEditorPaneWindow* paneWindow)
    {
        m_paneWindow = paneWindow;

        if (!paneWindow)
        {
            // Called from the window's destructor while its child widgets still use the systems, so release them a tick later.
            AZ::SystemTickBus::QueueFunction(
                []()
                {
                    auto systemComponent = MaterialEditorEditorSystemComponent::GetInstance();
                    if (systemComponent && !systemComponent->m_paneWindow)
                    {
                        systemComponent->ReleaseSystems();
                    }
                });
        }
    }

    void MaterialEditorEditorSystemComponent::ReleaseSystems()
    {
        if (!m_documentSystem)
        {
            return;
        }

        m_viewportSettingsSystem.reset();
        m_documentSystem.reset();
        SaveSettings();
    }

    void MaterialEditorEditorSystemComponent::LoadSettings()
    {
        auto registry = AZ::SettingsRegistry::Get();
        if (!registry)
        {
            return;
        }

        // The standalone window layout is meaningless to the pane and the key is shared with other tools, so keep it out of the
        // live registry and only remember it for saving.
        AZStd::string previousWindowState;
        const bool hadWindowState = registry->Get(previousWindowState, StandaloneWindowStateKey);
        registry->Remove(StandaloneWindowStateKey);

        const AZ::IO::FixedMaxPath settingsFilePath = GetUserSettingsFilePath();
        if (AZ::IO::SystemFile::Exists(settingsFilePath.c_str()))
        {
            registry->MergeSettingsFile(settingsFilePath.c_str(), AZ::SettingsRegistryInterface::Format::JsonMergePatch);
        }

        m_hasStandaloneWindowState = registry->Get(m_standaloneWindowState, StandaloneWindowStateKey);
        SetOrRemoveWindowState(*registry, hadWindowState, previousWindowState);

        // The default window layout is only merged automatically by the standalone application.
        const AZ::IO::FixedMaxPath layoutsFilePath =
            AZ::IO::FixedMaxPath(AZ::Utils::GetGemPath("MaterialEditor")) / "Registry/layouts.materialeditor.setreg";
        if (AZ::IO::SystemFile::Exists(layoutsFilePath.c_str()))
        {
            registry->MergeSettingsFile(layoutsFilePath.c_str(), AZ::SettingsRegistryInterface::Format::JsonMergePatch);
        }
    }

    void MaterialEditorEditorSystemComponent::SaveSettings()
    {
        auto registry = AZ::SettingsRegistry::Get();
        if (!registry)
        {
            return;
        }

        AZStd::string previousWindowState;
        const bool hadWindowState = registry->Get(previousWindowState, StandaloneWindowStateKey);
        SetOrRemoveWindowState(*registry, m_hasStandaloneWindowState, m_standaloneWindowState);

        // This override is only for the pane; saved, it would change how the standalone tool names its viewport.
        registry->Remove(RenameViewportContextKey);

        AtomToolsFramework::SaveSettingsToFile(
            GetUserSettingsFilePath(), { "/O3DE/AtomToolsFramework", "/O3DE/Atom/Tools", "/O3DE/Atom/MaterialEditor" });

        registry->Set(RenameViewportContextKey, false);
        SetOrRemoveWindowState(*registry, hadWindowState, previousWindowState);
    }
} // namespace MaterialEditor
