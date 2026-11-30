// Built without OpenCASCADE: the simple kernel (plain extrudes, no booleans).
#include "pensketch/kernel.h"

namespace pensketch {

std::unique_ptr<GeometryKernel> makeGeometryKernel() { return makeSimpleKernel(); }

}  // namespace pensketch
