#include "lab_m2/Cyberpunk7022/TrafficManager.hpp"
#include "lab_m2/Cyberpunk7022/Utils.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include "glm/gtc/type_ptr.hpp"
#include "glm/gtc/matrix_transform.hpp"

using namespace std;
using namespace m2;

namespace
{
    constexpr float kUniformCarSpeed = 10.5f;
    constexpr float kCarHeightY = 0.45f; // Fixed ride height above the roadway for all cars
    constexpr float kRingRadius = 48.0f; // Radius of the circular boulevard

    // Wraps a curve parameter u into [0, 1)
    float WrapUnit(float u)
    {
        u = fmod(u, 1.0f);
        return (u < 0.0f) ? (u + 1.0f) : u;
    }

    // Checks whether advancing along a route from prevU to newU crossed a trigger point targetU:
    //   prevU    - car's normalized route progress [0, 1) at the previous frame
    //   newU     - car's normalized route progress [0, 1) after this frame's step
    //   targetU  - trigger position [0, 1) on the route (e.g. start of an intersection turn)
    //   isClosed - true for circular loops (handles wrap-around when newU < prevU across 1.0 -> 0.0)
    bool CrossedParameter(float prevU, float newU, float targetU, bool isClosed)
    {
        if (!isClosed || newU >= prevU)
        {
            // Normal forward step without wrapping: targetU lies strictly between prevU and newU
            return (targetU > prevU && targetU <= newU);
        }
        // Closed loop wrapped past 1.0 -> 0.0: car covered (prevU, 1.0) U [0.0, newU]
        return (targetU > prevU || targetU <= newU);
    }
}

/**
 * @brief Evaluates a 3D position and unit forward direction along the route
 *
 * Supports both closed circular loops (wrapping around n segments) and open edge-to-edge
 * streets (spanning n - 1 segments with extrapolated ghost endpoints).
 *
 * @param u       Normalized route progress in [0, 1) (values outside [0, 1) are wrapped).
 * @param tangent Output unit-length forward direction vector along the curve at parameter u.
 * @return World-space 3D position on the route at parameter u.
 */
glm::vec3 Route::Sample(float u, glm::vec3 &tangent) const
{
    // Guard against degenerate routes with fewer than 2 waypoints
    if (waypoints.size() < 2)
    {
        tangent = glm::vec3(0, 0, 1);
        return waypoints.empty() ? glm::vec3(0) : waypoints[0];
    }

    int n = static_cast<int>(waypoints.size());
    // Wrap u into [0, 1) so continuous progress loops seamlessly
    float u_wrapped = WrapUnit(u);

    // 4 Catmull-Rom control points (p1 -> p2 is the active segment; p0, p3 define entry/exit tangents)
    glm::vec3 p0, p1, p2, p3;
    float t = 0.0f;

    if (isClosed)
    {
        // Closed loop has n segments; scale [0, 1) -> [0, n) so:
        //   i1 = index of the segment's starting waypoint p1 (anchor used to derive i0, i2, i3 for [p1 -> p2])
        //   t  = fractional progress in [0, 1) within that single segment (0 = at p1, 1 = approaching p2)
        float t_scaled = u_wrapped * n;
        int i1 = static_cast<int>(t_scaled) % n;
        t = t_scaled - floor(t_scaled);

        // Wrap neighboring indices modulo n across the loop seam
        int i0 = (i1 - 1 + n) % n;
        int i2 = (i1 + 1) % n;
        int i3 = (i1 + 2) % n;

        p0 = waypoints[i0];
        p1 = waypoints[i1];
        p2 = waypoints[i2];
        p3 = waypoints[i3];
    }
    else
    {
        // Open route spans n - 1 segments from entry edge to exit edge without U-turning; scale [0, 1) -> [0, n - 1) so:
        //   i1 = index of the segment's starting waypoint p1 (anchor in [0, n - 2] for the active segment [p1 -> p2])
        //   t  = fractional progress in [0, 1] inside that single segment (0 = at p1, 1 = at p2)
        int numSegs = n - 1;
        float t_scaled = u_wrapped * numSegs;
        int i1 = static_cast<int>(floor(t_scaled));

        // Clamp against float rounding when u_wrapped is very close to 1.0
        if (i1 >= numSegs)
        {
            i1 = numSegs - 1;
            t = 1.0f;
        }
        else
        {
            t = t_scaled - i1;
        }

        p1 = waypoints[i1];
        p2 = waypoints[i1 + 1];

        // Reflect missing outer neighbors linearly so speed and tangent stay constant at road ends
        p0 = (i1 == 0) ? (2.0f * p1 - p2) : waypoints[i1 - 1];
        p3 = (i1 + 2 >= n) ? (2.0f * p2 - p1) : waypoints[i1 + 2];
    }

    float t2 = t * t;
    float t3 = t2 * t;

    // Evaluate cubic Catmull-Rom position passing smoothly through p1 (t=0) and p2 (t=1)
    glm::vec3 pos = 0.5f * (
        (2.0f * p1) +
        (-p0 + p2) * t +
        (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
        (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3
    );

    // Evaluate analytical first derivative dP/dt to obtain the exact curve tangent
    glm::vec3 tan = 0.5f * (
        (-p0 + p2) +
        2.0f * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t +
        3.0f * (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t2
    );

    // Normalize tangent into a unit direction vector (fallback to +Z if degenerate)
    if (glm::length(tan) > 0.0001f)
    {
        tangent = glm::normalize(tan);
    }
    else
    {
        tangent = glm::vec3(0, 0, 1);
    }

    return pos;
}

TrafficManager::TrafficManager()
{
}

TrafficManager::~TrafficManager()
{
}

void TrafficManager::Init()
{
    InitRoutes();
    InitTransitions();
    InitCars();
}

void TrafficManager::InitRoutes()
{
    routes.clear();

    // Helper: appends a 3-waypoint open straight avenue reaching +-72m
    // Cars disappear smoothly upon crossing +-69m
    auto AddStraightRoute = [&](const glm::vec3 &start, const glm::vec3 &end) {
        Route r;
        r.isClosed = false;
        r.waypoints = { start, 0.5f * (start + end), end };
        r.length = glm::distance(start, end); // Exact 144.0m world length
        routes.push_back(r);
    };

    // Main North-South (inner East lane +1.2) and Main East-West (inner South lane +1.2)
    AddStraightRoute(glm::vec3(  1.2f, 0.0f, -72.0f), glm::vec3(  1.2f, 0.0f,  72.0f));
    AddStraightRoute(glm::vec3(-72.0f, 0.0f,   1.2f), glm::vec3( 72.0f, 0.0f,   1.2f));

    // Smooth Circular Ring Boulevard (R = 48.0m, 24 uniform waypoints)
    {
        Route r;
        r.isClosed = true;
        const int numRingPoints = 24;
        for (int i = 0; i < numRingPoints; ++i)
        {
            float angle = (static_cast<float>(i) / static_cast<float>(numRingPoints)) * 2.0f * glm::pi<float>();
            r.waypoints.push_back(glm::vec3(kRingRadius * cosf(angle), 0.0f, kRingRadius * sinf(angle)));
        }
        r.length = 2.0f * glm::pi<float>() * kRingRadius; // Exact circumference
        routes.push_back(r);
    }

    // Main North-South (inner West lane -1.2) and Main East-West (inner North lane -1.2)
    AddStraightRoute(glm::vec3( -1.2f, 0.0f,  72.0f), glm::vec3( -1.2f, 0.0f, -72.0f));
    AddStraightRoute(glm::vec3( 72.0f, 0.0f,  -1.2f), glm::vec3(-72.0f, 0.0f,  -1.2f));

    // Secondary perimeter streets at x = +-26 and z = +-26
    AddStraightRoute(glm::vec3( 26.0f, 0.0f, -72.0f), glm::vec3( 26.0f, 0.0f,  72.0f));
    AddStraightRoute(glm::vec3(-26.0f, 0.0f,  72.0f), glm::vec3(-26.0f, 0.0f, -72.0f));
    AddStraightRoute(glm::vec3(-72.0f, 0.0f,  26.0f), glm::vec3( 72.0f, 0.0f,  26.0f));
    AddStraightRoute(glm::vec3( 72.0f, 0.0f, -26.0f), glm::vec3(-72.0f, 0.0f, -26.0f));

    // Outer lanes of the 4-lane Main North-South and Main East-West avenues (+-3.6)
    AddStraightRoute(glm::vec3(  3.6f, 0.0f, -72.0f), glm::vec3(  3.6f, 0.0f,  72.0f)); // N-S outer East lane
    AddStraightRoute(glm::vec3( -3.6f, 0.0f,  72.0f), glm::vec3( -3.6f, 0.0f, -72.0f)); // N-S outer West lane
    AddStraightRoute(glm::vec3(-72.0f, 0.0f,   3.6f), glm::vec3( 72.0f, 0.0f,   3.6f)); // E-W outer South lane
    AddStraightRoute(glm::vec3( 72.0f, 0.0f,  -3.6f), glm::vec3(-72.0f, 0.0f,  -3.6f)); // E-W outer North lane
}

// Automatically builds smooth cubic Bezier transitions at every valid road
// intersection (90-deg street crossings and 57-90 deg ring boulevard merges)
void TrafficManager::InitTransitions()
{
    // Registers a turn from route fromId to route toId around their crossing point:
    //   uFromInt = normalized progress u on fromId right at the intersection point
    //   uToInt   = normalized progress u on toId right at that same intersection point
    auto TryAddTransition = [&](int fromId, int toId, float uFromInt, float uToInt) {
        const Route &fromR = routes[fromId];
        const Route &toR = routes[toId];

        glm::vec3 dirFrom, dirTo;
        fromR.Sample(WrapUnit(uFromInt), dirFrom);
        toR.Sample(WrapUnit(uToInt), dirTo);

        // alignment = cos(turnAngle) in [-1, 1]:
        //   +1.0 = same direction, 0.0 = 90-deg turn, -1.0 = opposite U-turn
        float alignment = glm::dot(dirFrom, dirTo);
        if (alignment < -0.25f)
        {
            return;
        }

        //    turnDist = meters before/after the intersection where the turn arc starts/ends (larger for gentle merges)
        //    uStart   = normalized progress u on fromR where the car leaves its lane to start turning
        //    uEnd     = normalized progress u on toR where the car finishes turning into the new lane
        float turnDist = (alignment > 0.25f) ? 4.5f : 3.0f;
        float uStart = uFromInt - (turnDist / fromR.length);
        float uEnd = uToInt + (turnDist / toR.length);

        if (fromR.isClosed)
        {
            uStart = WrapUnit(uStart);
        }
        // Avoid intersections at the start/end the map
        else if (uStart <= 0.03f || uStart >= 0.97f)
        {
            return;
        }

        if (toR.isClosed)
        {
            uEnd = WrapUnit(uEnd);
        }
        // Avoid intersections at the start/end the map
        else if (uEnd <= 0.03f || uEnd >= 0.97f)
        {
            return;
        }

        routes[fromId].transitions.push_back({ toId, uStart, uEnd, turnDist });
    };

    const int numRoutes = static_cast<int>(routes.size());
    for (int i = 0; i < numRoutes; ++i)
    {
        if (routes[i].isClosed)
        {
            continue;
        }

        glm::vec3 startA = routes[i].waypoints.front();
        glm::vec3 endA = routes[i].waypoints.back();
        glm::vec3 dirA = glm::normalize(endA - startA);
        bool isNS_A = (std::abs(dirA.z) > 0.5f); // North-South

        // Straight <-> Perpendicular Straight intersections
        for (int j = 0; j < numRoutes; ++j)
        {
            if (i == j || routes[j].isClosed)
            {
                continue;
            }

            glm::vec3 startB = routes[j].waypoints.front();
            glm::vec3 endB = routes[j].waypoints.back();
            glm::vec3 dirB = glm::normalize(endB - startB);
            if (std::abs(glm::dot(dirA, dirB)) > 0.01f)
            {
                continue; // Parallel streets do not intersect
            }

            glm::vec3 inter = isNS_A
                ? glm::vec3(startA.x, 0.0f, startB.z)
                : glm::vec3(startB.x, 0.0f, startA.z);

            float uA = glm::dot(inter - startA, dirA) / routes[i].length;
            float uB = glm::dot(inter - startB, dirB) / routes[j].length;
            TryAddTransition(i, j, uA, uB);
        }

        // Straight <-> Circular Ring Boulevard intersections
        float fixedCoord = isNS_A ? startA.x : startA.z;
        if (std::abs(fixedCoord) < kRingRadius)
        {
            float other = sqrtf(kRingRadius * kRingRadius - fixedCoord * fixedCoord);
            for (float sign : { -1.0f, 1.0f })
            {
                glm::vec3 inter = isNS_A
                    ? glm::vec3(fixedCoord, 0.0f, sign * other)
                    : glm::vec3(sign * other, 0.0f, fixedCoord);

                float uStraight = glm::dot(inter - startA, dirA) / routes[i].length;
                float uRing = WrapUnit(atan2f(inter.z, inter.x) / (2.0f * glm::pi<float>()));

                // Register both entering the ring (i -> 2) and exiting the ring (2 -> i)
                // 2 is the index of the circular ring boulevard
                TryAddTransition(i, 2, uStraight, uRing);
                TryAddTransition(2, i, uRing, uStraight);
            }
        }
    }
}

void TrafficManager::InitCars()
{
    cars.clear();

    vector<glm::vec3> carPalette = {
        glm::vec3(0.10f, 0.85f, 0.95f), // Cyan
        glm::vec3(0.95f, 0.15f, 0.65f), // Hot Pink / Magenta
        glm::vec3(0.95f, 0.80f, 0.15f), // Neon Yellow / Gold
        glm::vec3(0.60f, 0.10f, 0.95f), // Purple
        glm::vec3(0.15f, 0.95f, 0.50f), // Neon Mint
        glm::vec3(0.95f, 0.35f, 0.10f), // Neon Orange
        glm::vec3(0.95f, 0.10f, 0.20f), // Crimson
        glm::vec3(0.20f, 0.60f, 1.00f)  // Electric Blue
    };

    const int totalCars = 39; // 3 cars per route across all 13 lanes/routes
    for (int i = 0; i < totalCars; ++i)
    {
        CarInfo car;
        car.routeId = i % static_cast<int>(routes.size());
        car.progress = static_cast<float>(i / static_cast<int>(routes.size())) /
                       static_cast<float>(totalCars / static_cast<int>(routes.size()));

        // Every car shares the exact same constant world-space velocity (m/s) and fixed Y height
        car.speed = kUniformCarSpeed;
        car.carColor = carPalette[i % carPalette.size()];

        glm::vec3 tan;
        glm::vec3 basePos = routes[car.routeId].Sample(car.progress, tan);
        car.currentPosition = glm::vec3(basePos.x, kCarHeightY, basePos.z);
        car.currentDirection = tan;
        car.heading = atan2(tan.x, tan.z);
        car.isVisible = (std::abs(basePos.x) <= 69.0f && std::abs(basePos.z) <= 69.0f);

        cars.push_back(car);
    }
}

void TrafficManager::Update(float deltaTimeSeconds)
{
    // Cap delta time so a slow frame never skips past an intersection trigger
    float dt = (deltaTimeSeconds > 0.05f) ? 0.05f : deltaTimeSeconds;

    for (auto &car : cars)
    {
        glm::vec3 basePos(0.0f);
        glm::vec3 tan(0.0f, 0.0f, 1.0f);

        if (car.isTurning)
        {
            // Advance along the cubic Bezier turn at exact constant world speed via midpoint integration
            glm::vec3 d0 = Utils::EvalCubicBezierDeriv(car.turnP0, car.turnP1, car.turnP2, car.turnP3, car.turnT);
            float stepHalf = 0.5f * (car.speed * dt) / std::max(glm::length(d0), 0.1f);
            float midT = std::min(car.turnT + stepHalf, 1.0f);
            glm::vec3 dMid = Utils::EvalCubicBezierDeriv(car.turnP0, car.turnP1, car.turnP2, car.turnP3, midT);
            car.turnT += (car.speed * dt) / std::max(glm::length(dMid), 0.1f);

            if (car.turnT >= 1.0f)
            {
                // Turn finished: switch to the new route at targetProgress,
                // carrying over any extra distance traveled past 1.0 in this frame
                float overshootDist = (car.turnT - 1.0f) * glm::length(dMid);
                car.isTurning = false;
                car.routeId = car.targetRouteId;
                car.progress = WrapUnit(car.targetProgress + overshootDist / routes[car.routeId].length);
                basePos = routes[car.routeId].Sample(car.progress, tan);
            }
            else
            {
                basePos = Utils::EvalCubicBezier(car.turnP0, car.turnP1, car.turnP2, car.turnP3, car.turnT);
                glm::vec3 deriv = Utils::EvalCubicBezierDeriv(car.turnP0, car.turnP1, car.turnP2, car.turnP3, car.turnT);
                tan = (glm::length(deriv) > 0.0001f) ? glm::normalize(deriv) : car.currentDirection;
            }
        }
        else
        {
            const Route &route = routes[car.routeId];
            float prevU = car.progress;
            float deltaU = (car.speed * dt) / route.length;
            float rawNewU = prevU + deltaU;
            bool switchedRoute = false;

            // Check if the car reached any smooth intersection turn start along this route
            if (rawNewU < 1.0f || route.isClosed)
            {
                float wrappedNewU = WrapUnit(rawNewU);
                int turnChance = route.isClosed ? 20 : 25; // Balanced turning frequency across 4-lane crossings

                for (const auto &tr : route.transitions)
                {
                    // Check if the car crossed the transition parameter
                    if (CrossedParameter(prevU, wrappedNewU, tr.uStart, route.isClosed) &&
                        (rand() % 100) < turnChance)
                    {
                        // Build a cubic Bezier arc matching both incoming & outgoing tangents
                        glm::vec3 dirStart, dirEnd;
                        car.turnP0 = route.Sample(tr.uStart, dirStart);
                        car.turnP3 = routes[tr.toRoute].Sample(tr.uEnd, dirEnd);

                        float handle = tr.turnDist * 0.55f; // aproximation for a quarter circle
                        car.turnP1 = car.turnP0 + dirStart * handle;
                        car.turnP2 = car.turnP3 - dirEnd * handle;

                        car.isTurning = true;
                        car.targetRouteId = tr.toRoute;
                        car.targetProgress = tr.uEnd;

                        // Carry over the fractional distance past tr.uStart into turnT
                        float passedU = wrappedNewU - tr.uStart;
                        if (passedU < 0.0f) passedU += 1.0f;
                        float passedDist = passedU * route.length;
                        glm::vec3 initDeriv = Utils::EvalCubicBezierDeriv(car.turnP0, car.turnP1, car.turnP2, car.turnP3, 0.0f);
                        car.turnT = std::min(passedDist / std::max(glm::length(initDeriv), 0.1f), 0.99f);

                        basePos = Utils::EvalCubicBezier(car.turnP0, car.turnP1, car.turnP2, car.turnP3, car.turnT);
                        glm::vec3 deriv = Utils::EvalCubicBezierDeriv(car.turnP0, car.turnP1, car.turnP2, car.turnP3, car.turnT);
                        tan = (glm::length(deriv) > 0.0001f) ? glm::normalize(deriv) : dirStart;
                        switchedRoute = true;
                        break;
                    }
                }
            }

            if (!switchedRoute)
            {
                if (!route.isClosed && rawNewU >= 1.0f)
                {
                    // Car exited the map boundary: re-enter smoothly on a randomly chosen open street
                    int nextRoute = rand() % static_cast<int>(routes.size());
                    if (routes[nextRoute].isClosed)
                    {
                        nextRoute = (nextRoute + 1) % static_cast<int>(routes.size());
                    }
                    car.routeId = nextRoute;
                    car.progress = WrapUnit(rawNewU);
                }
                else
                {
                    car.progress = WrapUnit(rawNewU);
                }

                basePos = routes[car.routeId].Sample(car.progress, tan);
            }
        }

        // Hide cars once they cross the +-69m green floor border (they re-enter from the opposite edge)
        car.isVisible = (std::abs(basePos.x) <= 69.0f && std::abs(basePos.z) <= 69.0f);

        // Keep every car at the exact same fixed Y height above the roadway
        car.currentPosition = glm::vec3(basePos.x, kCarHeightY, basePos.z);
        car.currentDirection = tan;
        car.heading = atan2(tan.x, tan.z);
    }
}

void TrafficManager::RenderCars(Shader *shader,
                                const std::unordered_map<std::string, Mesh*> &meshes,
                                const glm::mat4 &viewMatrix,
                                const glm::mat4 &projMatrix,
                                const glm::vec3 *cullOrigin,
                                float cullRadius)
{
    glUseProgram(shader->program);

    glUniformMatrix4fv(shader->loc_view_matrix, 1, GL_FALSE, glm::value_ptr(viewMatrix));
    glUniformMatrix4fv(shader->loc_projection_matrix, 1, GL_FALSE, glm::value_ptr(projMatrix));

    // Cache uniform locations once per pass
    GLint locModel = shader->loc_model_matrix;
    GLint locColor = shader->GetUniformLocation("object_color");
    GLint locEmissive = shader->GetUniformLocation("emissive_factor");
    GLint locUseTex = shader->GetUniformLocation("use_texture");

    if (locUseTex != -1) glUniform1i(locUseTex, 0);

    Mesh *carMesh = meshes.at("masina");
    float cullDistSq = cullRadius * cullRadius;

    for (const auto &car : cars)
    {
        // Skip cars outside the map floor boundary
        if (!car.isVisible)
        {
            continue;
        }

        // Skip distant cars during spotlight shadow passes when distance culling is enabled
        if (cullOrigin != nullptr)
        {
            float dx = car.currentPosition.x - cullOrigin->x;
            float dz = car.currentPosition.z - cullOrigin->z;
            if (dx * dx + dz * dz > cullDistSq)
            {
                continue;
            }
        }

        // Car body: rotated 180 degrees around Y so headlights face the travel direction
        glm::mat4 model = glm::translate(glm::mat4(1), car.currentPosition);
        model = glm::rotate(model, car.heading + glm::pi<float>(), glm::vec3(0, 1, 0));
        model = glm::scale(model, glm::vec3(1.4f));

        glUniformMatrix4fv(locModel, 1, GL_FALSE, glm::value_ptr(model));
        if (locColor != -1)    glUniform3fv(locColor, 1, glm::value_ptr(car.carColor));
        if (locEmissive != -1) glUniform1f(locEmissive, 0.0f);
        carMesh->Render();
    }
}
