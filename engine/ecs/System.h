#pragma once

namespace zenigh {

class World;

class System {
public:
    virtual ~System() = default;
    virtual void Update(World& world, double dt) = 0;
};

} // namespace zenigh
