/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AtomToolsFramework/Document/AtomToolsDocumentSystemRequestBus.h>
#include <AtomToolsFramework/Document/CreateDocumentDialog.h>
#include <AtomToolsFramework/Util/Util.h>
#include <AzCore/Component/TickBus.h>
#include <AzCore/Interface/Interface.h>
#include <AzToolsFramework/ActionManager/HotKey/HotKeyManagerInterface.h>
#include <AzToolsFramework/ActionManager/HotKey/HotKeyWidgetRegistrationInterface.h>
#include <AzToolsFramework/AssetBrowser/AssetBrowserEntry.h>
#include <Editor/MaterialEditorEditorSystemComponent.h>
#include <Editor/MaterialEditorPaneWindow.h>

#include <QAction>
#include <QCloseEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMenuBar>

namespace MaterialEditor
{
    namespace
    {
        //! The window queries the tool systems while constructing, so create them before the base class constructor runs.
        const AZ::Crc32& EnsureToolSystems()
        {
            if (auto systemComponent = MaterialEditorEditorSystemComponent::GetInstance())
            {
                systemComponent->EnsureSystemsInitialized();
            }
            return MaterialEditorEditorSystemComponent::ToolId;
        }

        AtomToolsFramework::DocumentTypeInfoVector GetRegisteredDocumentTypes()
        {
            AtomToolsFramework::DocumentTypeInfoVector documentTypes;
            AtomToolsFramework::AtomToolsDocumentSystemRequestBus::EventResult(
                documentTypes,
                MaterialEditorEditorSystemComponent::ToolId,
                &AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Events::GetRegisteredDocumentTypes);
            return documentTypes;
        }

        void CreateDocumentFromFile(const AZStd::string& sourcePath, const AZStd::string& targetPath)
        {
            AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Event(
                MaterialEditorEditorSystemComponent::ToolId,
                &AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Events::CreateDocumentFromFilePath,
                sourcePath,
                targetPath);
        }
    } // namespace

    MaterialEditorPaneWindow::MaterialEditorPaneWindow(QWidget* parent)
        : MaterialEditorMainWindow(EnsureToolSystems(), parent)
    {
        if (auto systemComponent = MaterialEditorEditorSystemComponent::GetInstance())
        {
            systemComponent->SetPaneWindow(this);
        }

        // Queues the assignment when the pane is restored before the action manager has finished registering.
        if (auto registration = AZ::Interface<AzToolsFramework::HotKeyWidgetRegistrationInterface>::Get())
        {
            registration->AssignWidgetToActionContext(
                AZStd::string(MaterialEditorEditorSystemComponent::ActionContextIdentifier), this);
        }

        AzToolsFramework::AssetBrowser::AssetBrowserInteractionNotificationBus::Handler::BusConnect();
    }

    MaterialEditorPaneWindow::~MaterialEditorPaneWindow()
    {
        AzToolsFramework::AssetBrowser::AssetBrowserInteractionNotificationBus::Handler::BusDisconnect();

        if (auto hotKeyManagerInterface = AZ::Interface<AzToolsFramework::HotKeyManagerInterface>::Get())
        {
            hotKeyManagerInterface->RemoveWidgetFromActionContext(
                AZStd::string(MaterialEditorEditorSystemComponent::ActionContextIdentifier), this);
        }

        // closeEvent normally prompts and closes documents first; this covers a forced close.
        AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Event(
            m_toolId, &AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Events::CloseAllDocuments);

        if (auto systemComponent = MaterialEditorEditorSystemComponent::GetInstance())
        {
            systemComponent->SetPaneWindow(nullptr);
        }
    }

    void MaterialEditorPaneWindow::CreateMenus(QMenuBar* menuBar)
    {
        MaterialEditorMainWindow::CreateMenus(menuBar);
        ScopeShortcutsToPane(menuBar->actions());
    }

    void MaterialEditorPaneWindow::ScopeShortcutsToPane(const QList<QAction*>& menuActions)
    {
        for (QAction* action : menuActions)
        {
            if (QMenu* subMenu = action->menu())
            {
                ScopeShortcutsToPane(subMenu->actions());
            }
            else if (!action->shortcut().isEmpty())
            {
                // The action context watcher triggers the actions of this widget, so Qt must not also match them window wide,
                // where they would be ambiguous with the Editor's own Save, Undo and Open.
                action->setShortcutContext(Qt::WidgetShortcut);
                addAction(action);
            }
        }
    }

    bool MaterialEditorPaneWindow::event(QEvent* event)
    {
        if (event->type() == QEvent::ShortcutOverride)
        {
            // Reached when no enabled action of the pane matched. Keys that edit things must not fall through to the level:
            // an Undo with nothing left to undo here would otherwise undo a level edit.
            const auto keyEvent = static_cast<QKeyEvent*>(event);
            const QKeySequence pressed(keyEvent->keyCombination());

            bool isEditingKey = pressed == QKeySequence(Qt::CTRL | Qt::Key_S) || pressed == QKeySequence(Qt::CTRL | Qt::Key_Z) ||
                pressed == QKeySequence(Qt::CTRL | Qt::Key_Y) || pressed == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z) ||
                pressed == QKeySequence(Qt::CTRL | Qt::Key_D) || pressed == QKeySequence(Qt::Key_Delete);

            for (const QAction* action : actions())
            {
                isEditingKey = isEditingKey || action->shortcut() == pressed;
            }

            if (isEditingKey)
            {
                event->accept();
                return true;
            }
        }

        return MaterialEditorMainWindow::event(event);
    }

    void MaterialEditorPaneWindow::closeEvent(QCloseEvent* closeEvent)
    {
        MaterialEditorMainWindow::closeEvent(closeEvent);

        // Cancelled at the prompt for unsaved documents.
        if (!closeEvent->isAccepted())
        {
            return;
        }

        // Quitting the Editor ends the process before any destructor or Deactivate can save, so write the settings now.
        if (m_assetBrowser)
        {
            m_assetBrowser->SaveSettings();
        }

        if (auto systemComponent = MaterialEditorEditorSystemComponent::GetInstance())
        {
            systemComponent->SaveSettings();
        }
    }

    void MaterialEditorPaneWindow::AddContextMenuActions(
        QWidget* caller, QMenu* menu, const AZStd::vector<const AzToolsFramework::AssetBrowser::AssetBrowserEntry*>& entries)
    {
        using AzToolsFramework::AssetBrowser::AssetBrowserEntry;

        // Every asset browser in the Editor sends this; only add to the one inside this window.
        const QWidget* ancestor = caller;
        while (ancestor && ancestor != this)
        {
            ancestor = ancestor->parentWidget();
        }

        if (!ancestor || entries.empty() || !entries.front())
        {
            return;
        }

        // The same document actions AtomToolsDocumentApplication adds to the standalone asset browser.
        const AZStd::string path = entries.front()->GetFullPath();
        if (entries.front()->GetEntryType() == AssetBrowserEntry::AssetEntryType::Source)
        {
            for (const auto& documentType : GetRegisteredDocumentTypes())
            {
                if (documentType.IsSupportedExtensionToOpen(path))
                {
                    menu->addAction(QObject::tr("Open In This Pane"), [path]() {
                        AZ::SystemTickBus::QueueFunction([path]() {
                            AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Event(
                                MaterialEditorEditorSystemComponent::ToolId,
                                &AtomToolsFramework::AtomToolsDocumentSystemRequestBus::Events::OpenDocument,
                                path);
                        });
                    });
                }

                if (documentType.IsSupportedExtensionToCreate(path))
                {
                    const QString actionName = documentType.IsSupportedExtensionToSave(path)
                        ? QObject::tr("Create Child %1 In This Pane...").arg(documentType.m_documentTypeName.c_str())
                        : QObject::tr("Create %1 In This Pane...").arg(documentType.m_documentTypeName.c_str());

                    menu->addAction(actionName, [path, documentType]() {
                        const auto savePath = AtomToolsFramework::GetSaveFilePathFromDialog(
                            {}, documentType.m_supportedExtensionsToSave, documentType.m_documentTypeName);
                        if (!savePath.empty())
                        {
                            CreateDocumentFromFile(path, savePath);
                        }
                    });
                }
            }
        }
        else if (entries.front()->GetEntryType() == AssetBrowserEntry::AssetEntryType::Folder)
        {
            for (const auto& documentType : GetRegisteredDocumentTypes())
            {
                menu->addAction(
                    QObject::tr("Create %1 In This Pane...").arg(documentType.m_documentTypeName.c_str()),
                    [this, path, documentType]() {
                        AtomToolsFramework::CreateDocumentDialog dialog(documentType, path.c_str(), this);
                        dialog.adjustSize();

                        if (dialog.exec() == QDialog::Accepted && !dialog.m_sourcePath.isEmpty() && !dialog.m_targetPath.isEmpty())
                        {
                            CreateDocumentFromFile(
                                dialog.m_sourcePath.toUtf8().constData(), dialog.m_targetPath.toUtf8().constData());
                        }
                    });
            }
        }
    }
} // namespace MaterialEditor
