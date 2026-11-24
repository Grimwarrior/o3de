/*
 * Copyright (c) Contributors to the Open 3D Engine Project.
 * For complete copyright and license terms please see the LICENSE at the root of this distribution.
 *
 * SPDX-License-Identifier: Apache-2.0 OR MIT
 *
 */

#pragma once

#include <ScriptCanvas/Core/GraphData.h>

namespace ScriptCanvas
{
    class Graph;

    namespace Grammar
    {
        //! Builds the endpoint map of a graph with every translation-transparent node (a reroute) spliced out.
        //! A chain of reroutes becomes direct connections between the real nodes at its ends, and a chain that
        //! does not reach a real node leaves the real endpoint it touches unconnected.
        //! A disabled reroute ends its chain, like a disabled node on a direct connection.
        AZStd::unordered_multimap<Endpoint, Endpoint> MakeRerouteFreeEndpointMap(const GraphData& graphData);

        //! While alive, the graph is the reroute-free graph the parser and translator work on: its node list has
        //! no reroutes and every connection query answers from MakeRerouteFreeEndpointMap.
        //! Only the node list and the endpoint lookup table change (the connection entities and the nodes
        //! themselves are untouched), and both are restored when this goes out of scope.
        //! A graph without reroutes is not touched at all.
        class ScopedRerouteFreeGraph
        {
        public:
            explicit ScopedRerouteFreeGraph(const Graph* graph);
            ~ScopedRerouteFreeGraph();

            ScopedRerouteFreeGraph(const ScopedRerouteFreeGraph&) = delete;
            ScopedRerouteFreeGraph& operator=(const ScopedRerouteFreeGraph&) = delete;

        private:
            GraphData* m_graphData = nullptr;
            AZStd::vector<AZ::Entity*> m_reroutes;
            AZStd::unordered_multimap<Endpoint, Endpoint> m_editorEndpointMap;
        };
    } // namespace Grammar
} // namespace ScriptCanvas
