#pragma once

#include <vector>
#include <string>
#include <unordered_map>

#include "glm/glm.hpp"
#include "core/gpu/mesh.h"
#include "core/gpu/shader.h"

namespace m2
{
    // Smooth cubic Bezier turn linking one road to an intersecting road
    struct RouteTransition
    {
        int toRoute;            // Destination route index
        float uStart;           // Parameter on the current route where the turn arc begins
        float uEnd;             // Parameter on the destination route where the turn arc ends
        float turnDist;         // Distance from intersection to arc endpoints (controls curve radius)
    };

    // Route: Open edge-to-edge path or closed loop with spline sampling
    struct Route
    {
        std::vector<glm::vec3> waypoints; // sampling points for the spline
        bool isClosed = true;   // false = open road reaching map edges; true = closed circular loop
        float length = 144.0f;  // Total world-space arc length for uniform car velocity
        std::vector<RouteTransition> transitions; // All smooth turns departing from this route

        // Interpolates a point along the route spline (u is [0, length])
        glm::vec3 Sample(float u, glm::vec3 &tangent) const;
    };

    // CarInfo: State of a science-fiction vehicle traversing city roads
    struct CarInfo
    {
        int routeId;
        float progress;
        float speed;            // Uniform world-space velocity in meters/second
        bool isVisible;         // false while outside the [-69, 69] green map floor
        glm::vec3 currentPosition;
        glm::vec3 currentDirection;
        float heading; // in radians
        glm::vec3 carColor;     // Shared color for both the car body and its spotlight headlights

        bool isTurning = false;
        int targetRouteId = -1;                 // Index of the destination route the car will enter after the turn
        float targetProgress = 0.0f;            // Destination route progress u in [0, 1) past the intersection where the turn arc ends
        float turnT = 0.0f;                     // Local progress t in [0, 1] along the active Bezier turn (0 = start, 1 = end)
        glm::vec3 turnP0, turnP1, turnP2, turnP3; // 4 cubic Bezier control points (start, start tangent, end tangent, end)
    };

    // TrafficManager: Manages city traffic routes, smooth intersection turns, and car rendering
    class TrafficManager
    {
     public:
        TrafficManager();
        ~TrafficManager();

        void Init();
        void Update(float deltaTimeSeconds);
        // Renders all visible hover cars; optionally culls cars outside cullRadius (XZ) from cullOrigin
        void RenderCars(Shader *shader,
                        const std::unordered_map<std::string, Mesh*> &meshes,
                        const glm::mat4 &viewMatrix,
                        const glm::mat4 &projMatrix,
                        const glm::vec3 *cullOrigin = nullptr,
                        float cullRadius = 0.0f);

        const std::vector<CarInfo>& GetCars() const { return cars; }
        const std::vector<Route>& GetRoutes() const { return routes; }

     private:
        void InitRoutes();
        void InitTransitions();
        void InitCars();

     private:
        std::vector<Route> routes;
        std::vector<CarInfo> cars;
    };
}   // namespace m2
