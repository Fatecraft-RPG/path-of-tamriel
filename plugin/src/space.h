#pragma once

namespace pot::game
{
	inline constexpr float kUnitsPerFoot = 21.33f;

	[[nodiscard]] inline RE::NiPoint3 ToPoint(const Spot& a_spot) { return { a_spot.x, a_spot.y, a_spot.z }; }
	[[nodiscard]] inline Spot         ToSpot(const RE::NiPoint3& a_point) { return { a_point.x, a_point.y, a_point.z }; }
	/// Flat, with a length of 1, or straight ahead for a point without a direction.
	[[nodiscard]] RE::NiPoint3 Flat(RE::NiPoint3 a_way);
	[[nodiscard]] RE::NiPoint3 Forward(float a_heading);

	/// Where a line first meets something solid that isn't alive.
	[[nodiscard]] std::optional<RE::NiPoint3> Ray(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to);
	/// The floor below (or a little above) a point, or the point itself when there is none.
	[[nodiscard]] RE::NiPoint3 Floor(const RE::NiPoint3& a_point, float a_up = 4, float a_down = 40);

	/// The middle of a body, standing or lying.
	[[nodiscard]] RE::NiPoint3 Middle(RE::TESObjectREFR& a_ref);
	/// Half the width of a body, in Skyrim's units.
	[[nodiscard]] float HalfWidth(RE::Actor& a_actor);
	/// From a point to the nearest part of a body, in Skyrim's units.
	[[nodiscard]] float Reach(const RE::NiPoint3& a_point, RE::Actor& a_actor);

	/// Gives every loose part of an object this speed, in units per second. Returns false when nothing can move.
	bool Push(RE::TESObjectREFR& a_ref, const RE::NiPoint3& a_velocity);

	/// Where the loose parts of an object are on average, and how fast they move. Returns false when it has none.
	[[nodiscard]] bool Drift(RE::TESObjectREFR& a_ref, RE::NiPoint3& a_middle, RE::NiPoint3& a_velocity);
	/// Whether someone could walk here. The point is moved onto the ground.
	[[nodiscard]] bool Walkable(RE::NiPoint3& a_point, float a_height);

	[[nodiscard]] RE::Projectile::ProjectileRot Angles(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to);

	/// What the camera looks along.
	void Sight(RE::NiPoint3& a_from, RE::NiPoint3& a_way);
}
