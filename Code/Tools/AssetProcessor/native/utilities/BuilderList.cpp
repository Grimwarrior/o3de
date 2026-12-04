/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <native/utilities/BuilderList.h>
#include <AzCore/std/sort.h>

namespace AssetProcessor
{
    void BuilderList::AddBuilder(AZStd::shared_ptr<Builder> builder, BuilderPurpose purpose)
    {
        if (purpose == BuilderPurpose::CreateJobs)
        {
            if (m_createJobsBuilder && m_createJobsBuilder->IsValid())
            {
                AZ_Error(
                    "BuilderList", false, "AddBuilder called with CreateJobs builder (%s) but a CreateJobs builder (%s) already exists and is valid",
                    builder->UuidString().c_str(), m_createJobsBuilder->UuidString().c_str());
                return;
            }

            m_createJobsBuilder = AZStd::move(builder);
        }
        else
        {
            m_builders.emplace(builder->GetUuid(), builder);
        }
    }

    AZStd::shared_ptr<Builder> BuilderList::Find(AZ::Uuid uuid)
    {
        if (m_createJobsBuilder && m_createJobsBuilder->GetUuid() == uuid)
        {
            return m_createJobsBuilder;
        }

        auto itr = m_builders.find(uuid);

        return itr != m_builders.end() ? itr->second : nullptr;
    }

    BuilderRef BuilderList::GetFirst(BuilderPurpose purpose)
    {
        if (purpose == BuilderPurpose::CreateJobs)
        {
            if (m_createJobsBuilder)
            {
                if (m_createJobsBuilder->IsReadyToWork())
                {
                    m_createJobsBuilder->PumpCommunicator();

                    if (m_createJobsBuilder->IsValid())
                    {
                        return BuilderRef(m_createJobsBuilder);
                    }

                    m_createJobsBuilder = nullptr;
                }
                else
                {
                    AZ_Warning(
                        "BuilderList",
                        false,
                        "CreateJobs builder requested but existing builder is already busy.  There should not be multiple parallel "
                        "requests for CreateJobs builders");
                }
            }

            return {};
        }

        for (auto itr = m_builders.begin(); itr != m_builders.end();)
        {
            auto& builder = itr->second;

            if (builder->IsReadyToWork())
            {
                builder->PumpCommunicator();

                if (builder->IsValid())
                {
                    return BuilderRef(builder);
                }

                itr = m_builders.erase(itr);
            }
            else
            {
                ++itr;
            }
        }

        return {};
    }

    AZStd::string BuilderList::RemoveByConnectionId(AZ::u32 connId)
    {
        AZStd::string uuidString;

        // Note that below the connectionId will be set to 0.
        // The builder might not be destroyed immediately if another thread is currently holding a reference.
        // If the builder is currently in use, this will signal to the waiting thread to not expect a reply
        // and fail the current job request.

        if (m_createJobsBuilder && m_createJobsBuilder->GetConnectionId() == connId)
        {
            uuidString = m_createJobsBuilder->UuidString();
            m_createJobsBuilder->m_connectionId = 0;
            m_createJobsBuilder = nullptr;

            return uuidString;
        }
        else
        {
            for (auto itr = m_builders.begin(); itr != m_builders.end(); ++itr)
            {
                auto& builder = itr->second;

                if (builder->GetConnectionId() == connId)
                {
                    uuidString = builder->UuidString();
                    builder->m_connectionId = 0;
                    m_builders.erase(itr);

                    return uuidString;
                }
            }
        }

        return {};
    }

    void BuilderList::RemoveByUuid(AZ::Uuid uuid)
    {
        if (m_createJobsBuilder && m_createJobsBuilder->GetUuid() == uuid)
        {
            m_createJobsBuilder = nullptr;
        }
        else
        {
            m_builders.erase(uuid);
        }
    }

    AZStd::vector<AZStd::shared_ptr<Builder>> BuilderList::RetireIdleBuilders(
        AZ::u64 nowMs, AZ::u64 idleTimeoutMs, size_t idleBuildersToKeep)
    {
        AZStd::vector<AZStd::shared_ptr<Builder>> idle;
        for (const auto& pair : m_builders)
        {
            if (pair.second->IsReadyToWork())
            {
                idle.push_back(pair.second);
            }
        }

        AZStd::vector<AZStd::shared_ptr<Builder>> retired;
        if (idle.size() <= idleBuildersToKeep)
        {
            return retired;
        }

        // Most recently used first; those stay warm.
        AZStd::sort(idle.begin(), idle.end(),
            [](const AZStd::shared_ptr<Builder>& lhs, const AZStd::shared_ptr<Builder>& rhs)
            {
                return lhs->GetLastActiveMs() > rhs->GetLastActiveMs();
            });

        for (size_t i = idleBuildersToKeep; i < idle.size(); ++i)
        {
            const AZ::u64 lastActiveMs = idle[i]->GetLastActiveMs();
            if (nowMs >= lastActiveMs && nowMs - lastActiveMs >= idleTimeoutMs)
            {
                m_builders.erase(idle[i]->GetUuid());
                retired.push_back(idle[i]);
            }
        }

        return retired;
    }

    void BuilderList::PumpIdleBuilders()
    {
        // idle builders will not have their event pump run inside the job that they are performing, so we need to pump them here.
        // these are all the builders that are "ready to work" ie aren't currently working.
        if (m_createJobsBuilder && m_createJobsBuilder->IsReadyToWork())
        {
            m_createJobsBuilder->PumpCommunicator();
        }

        for (auto pair : m_builders)
        {
            auto builder = pair.second;

            if (builder->IsReadyToWork())
            {
                builder->PumpCommunicator();
            }
        }
    }
}
