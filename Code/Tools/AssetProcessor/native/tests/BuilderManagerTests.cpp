/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#include <AzTest/AzTest.h>
#include <AzCore/UnitTest/TestTypes.h>

#include "BuilderManagerTests.h"
#include <AzCore/std/smart_ptr/make_shared.h>
#include <native/connection/connectionManager.h>

namespace UnitTests
{
    class BuilderManagerTest : public ::UnitTest::LeakDetectionFixture
    {

    };

    TEST_F(BuilderManagerTest, GetBuilder_ReservesFirstBuilderForCreateJobs)
    {
        ConnectionManager cm{nullptr};
        TestBuilderManager bm(&cm);

        // We start off with 1 builder pre-created
        ASSERT_EQ(bm.GetBuilderCreationCount(), 1);

        // Save off the uuid of the CreateJobs builder for later
        auto createJobsBuilderUuid = bm.GetBuilder(AssetProcessor::BuilderPurpose::CreateJobs)->GetUuid();

        constexpr int NumberOfBuilders = 15; // Start up several builders, more builders increases the chances of exposing a bug
        AZStd::vector<AssetProcessor::BuilderRef> builders;

        for (int i = 0; i < NumberOfBuilders; ++i)
        {
            builders.push_back(bm.GetBuilder(AssetProcessor::BuilderPurpose::ProcessJob));
        }

        // There should now be NumberOfBuilders + 1 builders, because the first one is reserved for CreateJobs
        ASSERT_EQ(bm.GetBuilderCreationCount(), NumberOfBuilders + 1);

        // Now if we request a CreateJob builder, we should get the same builder again
        ASSERT_EQ(bm.GetBuilder(AssetProcessor::BuilderPurpose::CreateJobs)->GetUuid(), createJobsBuilderUuid);

        // And the number of builders should remain the same
        ASSERT_EQ(bm.GetBuilderCreationCount(), NumberOfBuilders + 1);

        // Release the builders and check that we still get the same builder for CreateJobs
        builders = {};

        ASSERT_EQ(bm.GetBuilder(AssetProcessor::BuilderPurpose::CreateJobs)->GetUuid(), createJobsBuilderUuid);
        ASSERT_EQ(bm.GetBuilderCreationCount(), NumberOfBuilders + 1);
    }

    // BuilderList with access to the builders' last active times, for the idle retirement tests.
    class TestBuilderList : public AssetProcessor::BuilderList
    {
    public:
        AZStd::shared_ptr<TestBuilder> Add(const AssetUtilities::QuitListener& quitListener, int connectionId, AZ::u64 lastActiveMs)
        {
            auto builder = AZStd::make_shared<TestBuilder>(quitListener, AZ::Uuid::CreateRandom(), connectionId);
            builder->SetLastActiveMs(lastActiveMs);
            AddBuilder(builder, AssetProcessor::BuilderPurpose::ProcessJob);
            return builder;
        }

        size_t ProcessJobBuilderCount() const
        {
            return m_builders.size();
        }
    };

    TEST_F(BuilderManagerTest, RetireIdleBuilders_KeepsMostRecentlyUsedAndRetiresOnlyTimedOut)
    {
        AssetUtilities::QuitListener quitListener;
        TestBuilderList list;

        constexpr AZ::u64 Now = 1000000;
        constexpr AZ::u64 Timeout = 60000;

        auto newest = list.Add(quitListener, 1, Now - 70000);
        auto older = list.Add(quitListener, 2, Now - 80000);
        auto oldest = list.Add(quitListener, 3, Now - 90000);
        auto recent = list.Add(quitListener, 4, Now - 1000); // idle, but not long enough

        // Keep 1: the most recently used idle builder ("recent") stays; of the rest, all three timed out.
        auto retired = list.RetireIdleBuilders(Now, Timeout, 1);
        EXPECT_EQ(retired.size(), 3);
        EXPECT_EQ(list.ProcessJobBuilderCount(), 1);
        EXPECT_NE(list.Find(recent->GetUuid()), nullptr);
        EXPECT_EQ(list.Find(newest->GetUuid()), nullptr);
        EXPECT_EQ(list.Find(older->GetUuid()), nullptr);
        EXPECT_EQ(list.Find(oldest->GetUuid()), nullptr);
    }

    TEST_F(BuilderManagerTest, RetireIdleBuilders_NeverRetiresBusyOrRecentBuilders)
    {
        AssetUtilities::QuitListener quitListener;
        TestBuilderList list;

        constexpr AZ::u64 Now = 1000000;
        constexpr AZ::u64 Timeout = 60000;

        auto busy = list.Add(quitListener, 1, Now - 500000);
        auto idleOld = list.Add(quitListener, 2, Now - 400000);
        auto idleRecent = list.Add(quitListener, 3, Now - 100);

        AssetProcessor::BuilderRef busyRef(busy); // marks it busy

        // Keep 0: only the idle builder past the timeout goes.
        auto retired = list.RetireIdleBuilders(Now, Timeout, 0);
        ASSERT_EQ(retired.size(), 1);
        EXPECT_EQ(retired[0]->GetUuid(), idleOld->GetUuid());
        EXPECT_NE(list.Find(busy->GetUuid()), nullptr);
        EXPECT_NE(list.Find(idleRecent->GetUuid()), nullptr);

        // Nothing left to retire while there are no more idle builders than we keep.
        busyRef.release();
        busy->SetLastActiveMs(Now - 500000);
        EXPECT_TRUE(list.RetireIdleBuilders(Now, Timeout, 2).empty());
    }

    TEST_F(BuilderManagerTest, BuilderRefRelease_UpdatesLastActiveTime)
    {
        AssetUtilities::QuitListener quitListener;
        auto builder = AZStd::make_shared<TestBuilder>(quitListener, AZ::Uuid::CreateRandom(), 1);
        builder->SetLastActiveMs(0);

        {
            AssetProcessor::BuilderRef ref(builder);
        }

        EXPECT_GT(builder->GetLastActiveMs(), 0);
        EXPECT_LE(builder->GetLastActiveMs(), AssetProcessor::Builder::NowMs());
    }

    AZ::Outcome<void, AZStd::string> TestBuilder::Start(AssetProcessor::BuilderPurpose /*purpose*/)
    {
        return AZ::Success();
    }

    TestBuilderManager::TestBuilderManager(ConnectionManager* connectionManager): BuilderManager(connectionManager)
    {
        TestBuilderManager::AddNewBuilder(AssetProcessor::BuilderPurpose::CreateJobs);
    }

    int TestBuilderManager::GetBuilderCreationCount() const
    {
        return m_connectionCounter;
    }

    AZStd::shared_ptr<AssetProcessor::Builder> TestBuilderManager::AddNewBuilder(AssetProcessor::BuilderPurpose purpose)
    {
        auto uuid = AZ::Uuid::CreateRandom();
        auto builder = AZStd::make_shared<TestBuilder>(m_quitListener, uuid, ++m_connectionCounter);

        m_builderList.AddBuilder(builder, purpose);

        return builder;
    }
}
