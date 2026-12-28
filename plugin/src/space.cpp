#include "Mod.h"
#include "space.h"

namespace pot::game
{
	namespace
	{
		RE::PlayerCharacter* Player() { return RE::PlayerCharacter::GetSingleton(); }
	}

	RE::NiPoint3 Flat(RE::NiPoint3 a_way)
	{
		a_way.z = 0;
		const float length = a_way.Length();
		return length < 0.001f ? Forward(RE::PlayerCharacter::GetSingleton()->GetAngleZ()) : a_way / length;
	}

	RE::NiPoint3 Forward(float a_heading) { return { std::sin(a_heading), std::cos(a_heading), 0 }; }

	std::optional<RE::NiPoint3> Ray(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		const auto* cell = player->GetParentCell();
		auto*       world = cell ? cell->GetbhkWorld() : nullptr;
		if (!world)
			return std::nullopt;
		const float scale = RE::bhkWorld::GetWorldScale();
		const auto  way = a_to - a_from;
		// Being of the player's own group, it goes through the player.
		RE::CFilter filter;
		player->GetCollisionFilterInfo(filter);
		filter.filter = (filter.filter & 0xFFFF0000) | static_cast<std::uint32_t>(RE::COL_LAYER::kLOS);
		const RE::BSReadLockGuard lock(world->worldLock);
		// Bodies and loose things are no walls, so the line goes on behind them.
		float gone = 0;
		for (int i = 0; i < 12 && gone < 1; ++i) {
			RE::bhkPickData pick;
			pick.rayInput.from = RE::hkVector4((a_from + way * gone) * scale);
			pick.rayInput.to = RE::hkVector4(a_to * scale);
			pick.rayInput.filterInfo = filter;
			world->PickObject(pick);
			if (!pick.rayOutput.HasHit())
				return std::nullopt;
			gone += (1 - gone) * pick.rayOutput.hitFraction;
			using Layer = RE::COL_LAYER;
			switch (static_cast<Layer>(pick.rayOutput.rootCollidable->broadPhaseHandle.collisionFilterInfo.filter & 0x7F)) {
			case Layer::kBiped:
			case Layer::kBipedNoCC:
			case Layer::kDeadBip:
			case Layer::kCharController:
			case Layer::kClutter:
			case Layer::kWeapon:
			case Layer::kProjectile:
			case Layer::kSpell:
			case Layer::kDebrisSmall:
				gone += 4 / std::max(4.0f, way.Length());
				break;
			default:
				return a_from + way * gone;
			}
		}
		return std::nullopt;
	}

	RE::NiPoint3 Floor(const RE::NiPoint3& a_point, float a_up, float a_down)
	{
		const RE::NiPoint3 top{ a_point.x, a_point.y, a_point.z + a_up * kUnitsPerFoot }, bottom{ a_point.x, a_point.y, a_point.z - a_down * kUnitsPerFoot };
		return Ray(top, bottom).value_or(a_point);
	}

	RE::NiPoint3 Middle(RE::TESObjectREFR& a_ref)
	{
		auto* actor = a_ref.As<RE::Actor>();
		auto* model = a_ref.Get3D();
		if (model && (!actor || actor->IsDead() || actor->IsInRagdollState()))
			return model->worldBound.center;
		auto at = a_ref.GetPosition();
		at.z += actor ? actor->GetHeight() * 0.55f : 0;
		return at;
	}

	float HalfWidth(RE::Actor& a_actor)
	{
		const auto low = a_actor.GetBoundMin(), high = a_actor.GetBoundMax();
		return std::clamp(std::min(high.x - low.x, high.y - low.y) * 0.5f * a_actor.GetBaseHeight(), 12.0f, 150.0f);
	}

	float Reach(const RE::NiPoint3& a_point, RE::Actor& a_actor)
	{
		const auto feet = a_actor.GetPosition();
		const auto middle = Middle(a_actor);
		// Lying bodies are measured from their middle, standing ones from the nearest height.
		if (a_actor.IsDead() || a_actor.IsInRagdollState())
			return std::max(0.0f, middle.GetDistance(a_point) - HalfWidth(a_actor));
		const float z = std::clamp(a_point.z, feet.z, feet.z + a_actor.GetHeight());
		const float flat = std::max(0.0f, std::hypot(a_point.x - feet.x, a_point.y - feet.y) - HalfWidth(a_actor));
		return std::hypot(flat, a_point.z - z);
	}

	namespace
	{
		struct Sleeper : RE::hkpEntity
		{
			using RE::hkpEntity::Activate;
		};
	}

	bool Push(RE::TESObjectREFR& a_ref, const RE::NiPoint3& a_velocity)
	{
		auto*       model = a_ref.Get3D();
		const auto* cell = a_ref.GetParentCell();
		auto*       world = cell ? cell->GetbhkWorld() : nullptr;
		if (!model || !world)
			return false;
		const RE::hkVector4 velocity(a_velocity * RE::bhkWorld::GetWorldScale());
		int                 moved = 0;
		const RE::BSWriteLockGuard lock(world->worldLock);
		RE::BSVisit::TraverseScenegraphCollision(model, [&](RE::bhkNiCollisionObject* a_part) {
			if (auto* body = a_part && a_part->body ? a_part->body->AsBhkRigidBody() : nullptr) {
				// Whatever has come to rest is asleep, and stays where it is until it is woken.
				if (auto* solid = body->GetRigidBody())
					static_cast<Sleeper*>(static_cast<RE::hkpEntity*>(solid))->Activate();
				body->SetLinearVelocity(velocity);
				++moved;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		return moved > 0;
	}

	bool Drift(RE::TESObjectREFR& a_ref, RE::NiPoint3& a_middle, RE::NiPoint3& a_velocity)
	{
		auto*       model = a_ref.Get3D();
		const auto* cell = a_ref.GetParentCell();
		auto*       world = cell ? cell->GetbhkWorld() : nullptr;
		if (!model || !world)
			return false;
		RE::NiPoint3 where, speed;
		int          parts = 0;
		const auto   add = [](RE::NiPoint3& a_sum, const RE::hkVector4& a_part) {
			float values[4];
			_mm_storeu_ps(values, a_part.quad);
			a_sum += { values[0], values[1], values[2] };
		};
		const RE::BSReadLockGuard lock(world->worldLock);
		RE::BSVisit::TraverseScenegraphCollision(model, [&](RE::bhkNiCollisionObject* a_part) {
			const auto* body = a_part && a_part->body ? a_part->body->AsBhkRigidBody() : nullptr;
			if (const auto* solid = body ? body->GetRigidBody() : nullptr) {
				add(where, solid->motion.motionState.transform.translation);
				add(speed, solid->motion.linearVelocity);
				++parts;
			}
			return RE::BSVisit::BSVisitControl::kContinue;
		});
		if (!parts)
			return false;
		const float scale = RE::bhkWorld::GetWorldScaleInverse() / static_cast<float>(parts);
		a_middle = where * scale;
		a_velocity = speed * scale;
		return true;
	}

	bool Walkable(RE::NiPoint3& a_point, float a_height)
	{
		const auto* cell = Player()->GetParentCell();
		if (cell && cell->IsExteriorCell())
			cell = RE::TES::GetSingleton()->GetCell(a_point);
		const auto* paths = cell ? cell->GetRuntimeData().navMeshes : nullptr;
		if (!paths)
			return false;
		float best = a_height;
		bool  found = false;
		for (const auto& mesh : paths->navMeshes) {
			if (!mesh)
				continue;
			for (const auto& triangle : mesh->triangles) {
				if (std::any_of(std::begin(triangle.vertices), std::end(triangle.vertices), [&](auto v) { return v >= mesh->vertices.size(); }))
					continue;
				const auto &a = mesh->vertices[triangle.vertices[0]].location, &b = mesh->vertices[triangle.vertices[1]].location, &c = mesh->vertices[triangle.vertices[2]].location;
				const float area = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
				if (std::abs(area) < 1)
					continue;
				const float u = ((b.y - c.y) * (a_point.x - c.x) + (c.x - b.x) * (a_point.y - c.y)) / area, v = ((c.y - a.y) * (a_point.x - c.x) + (a.x - c.x) * (a_point.y - c.y)) / area;
				if (u < 0 || v < 0 || u + v > 1)
					continue;
				const float z = u * a.z + v * b.z + (1 - u - v) * c.z;
				if (std::abs(z - a_point.z) < best) {
					best = std::abs(z - a_point.z);
					found = true;
					a_height = z;
				}
			}
		}
		if (found)
			a_point.z = a_height;
		return found;
	}

	RE::Projectile::ProjectileRot Angles(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to)
	{
		const auto  way = a_to - a_from;
		const float length = std::max(0.001f, way.Length());
		return { -std::asin(std::clamp(way.z / length, -1.0f, 1.0f)), std::atan2(way.x, way.y) };
	}

	void Sight(RE::NiPoint3& a_from, RE::NiPoint3& a_way)
	{
		auto*       player = RE::PlayerCharacter::GetSingleton();
		const auto* camera = RE::PlayerCamera::GetSingleton();
		auto        head = player->GetPosition();
		head.z += player->GetHeight() * 0.9f;
		if (!camera || !camera->cameraRoot) {
			a_from = head;
			a_way = Forward(player->GetAngleZ());
			return;
		}
		const auto& view = camera->cameraRoot->world;
		a_way = { view.rotate.entry[0][1], view.rotate.entry[1][1], view.rotate.entry[2][1] };
		a_way.Unitize();
		// Behind the player, the line starts beside them, so whatever stands between them and the camera doesn't count.
		a_from = view.translate + a_way * std::max(0.0f, (head - view.translate).Dot(a_way));
	}
}
