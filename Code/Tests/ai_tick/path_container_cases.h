// [TEMP] [CHOSEN, not recovered] Stored-cost comparisons in the shared tree template.
#pragma once
#include "../../BF2/AI/AIDLL/AI/Main/AIPathfindingSearchTypes.h"
#include <cstdint>

template<class Key> static void pathContainerCases()
{
    // Only the key and stored cost participate in these template operations.
    struct Node { Key m_key; float m_f; };
    using Tree=dice::hfe::ai::BinarySearchTree<Node,Node>;
    volatile float low=.13f,middle=.37f,high=.91f;
    volatile float unordered=std::numeric_limits<float>::quiet_NaN();
    Node root={1,middle},right={2,high},left={3,low},same={4,middle},nan={5,unordered};
    Tree tree(0);
    tree.insert(&root);tree.insert(&right);tree.insert(&left);
    tree.insert(&same);tree.insert(&nan);
    // 003AF9AB/003AFB7B and 003B2BEC/003B2C5C: equality and unordered go right.
    equal("003AF9AB initial right child",tree.m_root->m_right->m_data==&right,true);
    equal("003B2BEC equal root cost descends right then left",
          tree.m_root->m_right->m_left->m_data==&same,true);
    equal("003B2C5C unordered descends right",
          tree.m_root->m_right->m_right->m_data==&nan,true);
    // SETA at 003AF9CB/003AFB9B moves the cached minimum only on ordered greater.
    equal("003AF9CB stored minimum",tree.m_min->m_data==&left,true);
    equal("003B0C19 right subtree replaces removed node",tree.remove(&right)==&right,true);
    equal("003B0C1F replacement parent",tree.m_root->m_right->m_parent==tree.m_root,true);
    // 003B0C45/003B1115 and 003B2CD2/003B2D22: merging under NaN goes right.
    equal("003B0C45 unordered merge",
          tree.m_root->m_right->m_right->m_data==&same,true);
    equal("003B0BFB count decremented",tree.m_count,4);

    Tree unorderedRoot(1);
    unorderedRoot.insert(&nan);unorderedRoot.insert(&left);
    equal("003AF9CB unordered minimum stays",unorderedRoot.m_min->m_data==&nan,true);
    equal("003AF9AB unordered root routes finite cost right",
          unorderedRoot.m_root->m_right->m_data==&left,true);
}
