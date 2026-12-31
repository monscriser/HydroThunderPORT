#pragma once

namespace rex::system {
class IGraphicsSystem;
}

namespace ht {
void AttachD3dObserverProbe(rex::system::IGraphicsSystem* graphics);
}
