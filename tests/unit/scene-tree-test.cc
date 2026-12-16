#include "scene/scene-errors.hxx"
#include "scene/scene.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/style.hxx>
#include <utility>

using nacar::scene::NodeHandle;
using nacar::scene::NodeKind;
using nacar::scene::Scene;

namespace
{
Scene makeScene()
{
  auto created = Scene::create();
  REQUIRE(created.has_value());
  return std::move(*created);
}

NodeHandle makeNode(Scene& scene, NodeKind kind)
{
  auto created = scene.createNode(kind);
  REQUIRE(created.has_value());
  return *created;
}

void requireError(const nacar::Result<void>& result,
                  const nacar::ErrorDefinition& definition)
{
  REQUIRE(!(result.has_value()));
  CHECK(nacar::is(result.error(), definition));
}

void requireInvalid(const nacar::Result<void>& result)
{
  requireError(result, nacar::scene_errors::INVALID_NODE);
}

void requireLayoutMatchesScene(const Scene& scene)
{
  CHECK(scene.layoutNodeCount() == scene.nodeCount());
}
}

TEST_CASE("a new scene holds one group root with no parent", "[scene][tree]")
{
  auto scene = makeScene();
  const auto info = scene.info(scene.root());

  REQUIRE(info.has_value());
  CHECK(info->kind == NodeKind::group);
  CHECK(!(info->parent.has_value()));
  CHECK(info->childCount == 0);
  CHECK(scene.nodeCount() == 1);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("createNode makes a detached node of each kind", "[scene][tree]")
{
  auto scene = makeScene();
  const auto group = makeNode(scene, NodeKind::group);
  const auto rect = makeNode(scene, NodeKind::rect);
  const auto text = makeNode(scene, NodeKind::text);
  const auto image = makeNode(scene, NodeKind::image);

  CHECK(scene.info(group)->kind == NodeKind::group);
  CHECK(scene.info(rect)->kind == NodeKind::rect);
  CHECK(scene.info(text)->kind == NodeKind::text);
  CHECK(scene.info(image)->kind == NodeKind::image);
  CHECK(!(scene.info(rect)->parent.has_value()));
  CHECK(scene.nodeCount() == 5);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("appendChild links children in order", "[scene][tree]")
{
  auto scene = makeScene();
  const auto first = makeNode(scene, NodeKind::rect);
  const auto second = makeNode(scene, NodeKind::text);
  const auto third = makeNode(scene, NodeKind::image);
  REQUIRE(scene.appendChild(scene.root(), first).has_value());
  REQUIRE(scene.appendChild(scene.root(), second).has_value());
  REQUIRE(scene.appendChild(scene.root(), third).has_value());

  const auto root = scene.info(scene.root());
  REQUIRE(root.has_value());
  CHECK(root->childCount == 3);
  CHECK(root->firstChild == first);
  CHECK(root->lastChild == third);
  CHECK(scene.info(first)->nextSibling == second);
  CHECK(scene.info(second)->previousSibling == first);
  CHECK(scene.info(second)->nextSibling == third);
  CHECK(scene.info(third)->previousSibling == second);
  CHECK(!(scene.info(third)->nextSibling.has_value()));
  CHECK(!(scene.info(first)->previousSibling.has_value()));
  CHECK(scene.info(second)->parent == scene.root());
  requireLayoutMatchesScene(scene);
}

TEST_CASE("insertBefore places the child in front of its sibling",
          "[scene][tree]")
{
  auto scene = makeScene();
  const auto front = makeNode(scene, NodeKind::rect);
  const auto back = makeNode(scene, NodeKind::rect);
  const auto middle = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), front).has_value());
  REQUIRE(scene.appendChild(scene.root(), back).has_value());
  REQUIRE(scene.insertBefore(back, middle).has_value());

  CHECK(scene.info(scene.root())->firstChild == front);
  CHECK(scene.info(front)->nextSibling == middle);
  CHECK(scene.info(middle)->nextSibling == back);
  CHECK(scene.info(back)->previousSibling == middle);
  CHECK(scene.info(scene.root())->childCount == 3);

  const auto head = makeNode(scene, NodeKind::group);
  REQUIRE(scene.insertBefore(front, head).has_value());
  CHECK(scene.info(scene.root())->firstChild == head);
  CHECK(!(scene.info(head)->previousSibling.has_value()));
  CHECK(scene.info(front)->previousSibling == head);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("insertBefore rejects a sibling that has no parent",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto loose = makeNode(scene, NodeKind::rect);
  const auto child = makeNode(scene, NodeKind::rect);

  requireError(scene.insertBefore(loose, child),
               nacar::scene_errors::NO_PARENT);
  requireError(scene.insertBefore(scene.root(), child),
               nacar::scene_errors::NO_PARENT);
  CHECK(!(scene.info(child)->parent.has_value()));
}

TEST_CASE("a node with a parent cannot get a second parent",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto parent = makeNode(scene, NodeKind::group);
  const auto child = makeNode(scene, NodeKind::rect);
  const auto sibling = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), parent).has_value());
  REQUIRE(scene.appendChild(parent, child).has_value());
  REQUIRE(scene.appendChild(parent, sibling).has_value());

  requireError(scene.appendChild(scene.root(), child),
               nacar::scene_errors::ALREADY_ATTACHED);
  requireError(scene.insertBefore(sibling, child),
               nacar::scene_errors::ALREADY_ATTACHED);
  CHECK(scene.info(child)->parent == parent);
  CHECK(scene.info(parent)->childCount == 2);
}

TEST_CASE("the root cannot be appended, inserted, moved or removed",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto child = makeNode(scene, NodeKind::group);
  REQUIRE(scene.appendChild(scene.root(), child).has_value());

  requireError(scene.appendChild(child, scene.root()),
               nacar::scene_errors::ROOT_FIXED);
  requireError(scene.insertBefore(child, scene.root()),
               nacar::scene_errors::ROOT_FIXED);
  requireError(scene.reparent(scene.root(), child),
               nacar::scene_errors::ROOT_FIXED);
  requireError(scene.removeSubtree(scene.root()),
               nacar::scene_errors::ROOT_FIXED);
  CHECK(scene.info(scene.root())->childCount == 1);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("appending a node to its own descendant is a cycle",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto top = makeNode(scene, NodeKind::group);
  const auto bottom = makeNode(scene, NodeKind::group);
  REQUIRE(scene.appendChild(top, bottom).has_value());

  requireError(scene.appendChild(bottom, top), nacar::scene_errors::CYCLE);
  requireError(scene.appendChild(top, top), nacar::scene_errors::CYCLE);
  CHECK(!(scene.info(top)->parent.has_value()));
}

TEST_CASE("insertBefore inside a detached subtree is a cycle",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto top = makeNode(scene, NodeKind::group);
  const auto inner = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(top, inner).has_value());

  requireError(scene.insertBefore(inner, top), nacar::scene_errors::CYCLE);
  CHECK(!(scene.info(top)->parent.has_value()));
  CHECK(scene.info(top)->childCount == 1);
}

TEST_CASE("reparent moves a whole subtree and keeps its children",
          "[scene][tree]")
{
  auto scene = makeScene();
  const auto left = makeNode(scene, NodeKind::group);
  const auto right = makeNode(scene, NodeKind::group);
  const auto moved = makeNode(scene, NodeKind::rect);
  const auto grandchild = makeNode(scene, NodeKind::text);
  REQUIRE(scene.appendChild(scene.root(), left).has_value());
  REQUIRE(scene.appendChild(scene.root(), right).has_value());
  REQUIRE(scene.appendChild(left, moved).has_value());
  REQUIRE(scene.appendChild(moved, grandchild).has_value());

  REQUIRE(scene.reparent(moved, right).has_value());

  CHECK(scene.info(left)->childCount == 0);
  CHECK(!(scene.info(left)->firstChild.has_value()));
  CHECK(scene.info(right)->firstChild == moved);
  CHECK(scene.info(moved)->parent == right);
  CHECK(scene.info(moved)->firstChild == grandchild);
  CHECK(scene.info(grandchild)->parent == moved);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("reparent goes to the end of the new parent's children",
          "[scene][tree]")
{
  auto scene = makeScene();
  const auto target = makeNode(scene, NodeKind::group);
  const auto existing = makeNode(scene, NodeKind::rect);
  const auto mover = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), target).has_value());
  REQUIRE(scene.appendChild(target, existing).has_value());
  REQUIRE(scene.appendChild(scene.root(), mover).has_value());

  REQUIRE(scene.reparent(mover, target).has_value());

  CHECK(scene.info(target)->firstChild == existing);
  CHECK(scene.info(target)->lastChild == mover);
  CHECK(scene.info(existing)->nextSibling == mover);
  CHECK(scene.info(mover)->previousSibling == existing);
  CHECK(scene.info(scene.root())->childCount == 1);
}

TEST_CASE("reparent of a detached node attaches it", "[scene][tree]")
{
  auto scene = makeScene();
  const auto parent = makeNode(scene, NodeKind::group);
  const auto loose = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), parent).has_value());

  REQUIRE(scene.reparent(loose, parent).has_value());

  CHECK(scene.info(loose)->parent == parent);
  CHECK(scene.info(parent)->firstChild == loose);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("reparent into the subtree of the node itself is a cycle",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto outer = makeNode(scene, NodeKind::group);
  const auto inner = makeNode(scene, NodeKind::group);
  REQUIRE(scene.appendChild(scene.root(), outer).has_value());
  REQUIRE(scene.appendChild(outer, inner).has_value());

  requireError(scene.reparent(outer, inner), nacar::scene_errors::CYCLE);
  requireError(scene.reparent(outer, outer), nacar::scene_errors::CYCLE);
  CHECK(scene.info(outer)->parent == scene.root());
}

TEST_CASE("removeSubtree removes the node and everything below it",
          "[scene][tree]")
{
  auto scene = makeScene();
  const auto branch = makeNode(scene, NodeKind::group);
  const auto leaf = makeNode(scene, NodeKind::rect);
  const auto keep = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), branch).has_value());
  REQUIRE(scene.appendChild(branch, leaf).has_value());
  REQUIRE(scene.appendChild(scene.root(), keep).has_value());
  REQUIRE(scene.nodeCount() == 4);
  REQUIRE(scene.layoutNodeCount() == 4);

  REQUIRE(scene.removeSubtree(branch).has_value());

  CHECK(scene.nodeCount() == 2);
  CHECK(scene.info(scene.root())->firstChild == keep);
  CHECK(scene.info(scene.root())->childCount == 1);
  CHECK(!(scene.info(keep)->previousSibling.has_value()));
  requireLayoutMatchesScene(scene);
  CHECK(scene.layoutNodeCount() == 2);
}

TEST_CASE("removing a middle sibling joins its neighbours", "[scene][tree]")
{
  auto scene = makeScene();
  const auto first = makeNode(scene, NodeKind::rect);
  const auto middle = makeNode(scene, NodeKind::rect);
  const auto last = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), first).has_value());
  REQUIRE(scene.appendChild(scene.root(), middle).has_value());
  REQUIRE(scene.appendChild(scene.root(), last).has_value());

  REQUIRE(scene.removeSubtree(middle).has_value());

  CHECK(scene.info(first)->nextSibling == last);
  CHECK(scene.info(last)->previousSibling == first);
  CHECK(scene.info(scene.root())->childCount == 2);
}

TEST_CASE("removing a detached node frees it without touching the root",
          "[scene][tree]")
{
  auto scene = makeScene();
  const auto loose = makeNode(scene, NodeKind::rect);
  const auto child = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(loose, child).has_value());
  REQUIRE(scene.layoutNodeCount() == 3);

  REQUIRE(scene.removeSubtree(loose).has_value());

  CHECK(scene.nodeCount() == 1);
  CHECK(scene.info(scene.root())->childCount == 0);
  requireLayoutMatchesScene(scene);
}

TEST_CASE("a stale handle is rejected by every call and never touches a node",
          "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto old = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), old).has_value());
  REQUIRE(scene.removeSubtree(old).has_value());
  const auto reused = makeNode(scene, NodeKind::text);
  REQUIRE(scene.appendChild(scene.root(), reused).has_value());

  CHECK(!(old == reused));
  requireInvalid(scene.removeSubtree(old));
  CHECK(!(scene.info(old).has_value()));
  CHECK(nacar::is(scene.info(old).error(), nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.appendChild(scene.root(), old).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setVisible(old, false).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.reparent(old, scene.root()).error(),
                  nacar::scene_errors::INVALID_NODE));
  const auto detached = makeNode(scene, NodeKind::rect);
  CHECK(nacar::is(scene.appendChild(old, detached).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.insertBefore(old, detached).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.insertBefore(reused, old).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.reparent(reused, old).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setStyle(old, nacar::Style{}).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setHitTestable(old, false).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setClipsChildren(old, true).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setFill(old, nacar::scene::Color{}).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setOpacity(old, 0.5F).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setBorder(old, nacar::scene::Border{}).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setCorners(old, nacar::scene::Corners{}).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.setResource(old, 1U).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(scene.info(detached).has_value());
  CHECK(scene.info(reused)->kind == NodeKind::text);
  CHECK(scene.info(reused)->visible);
  CHECK(scene.info(scene.root())->childCount == 1);
}

TEST_CASE("a default node handle is never valid", "[scene][tree][errors]")
{
  auto scene = makeScene();
  const auto none = NodeHandle{};

  CHECK(nacar::is(scene.info(none).error(), nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.removeSubtree(none).error(),
                  nacar::scene_errors::INVALID_NODE));
  CHECK(nacar::is(scene.appendChild(scene.root(), none).error(),
                  nacar::scene_errors::INVALID_NODE));
}

TEST_CASE("a scene moves without losing its nodes", "[scene][tree]")
{
  auto scene = makeScene();
  const auto child = makeNode(scene, NodeKind::rect);
  REQUIRE(scene.appendChild(scene.root(), child).has_value());

  const auto moved = std::move(scene);

  CHECK(moved.info(child).has_value());
  CHECK(moved.info(moved.root())->childCount == 1);
}
