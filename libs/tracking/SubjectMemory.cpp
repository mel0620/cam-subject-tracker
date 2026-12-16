#include "SubjectMemory.hpp"

namespace cst {
void SubjectMemory::clear() {}
void SubjectMemory::remember(LookPtr) {}
void SubjectMemory::restore(std::vector<LookPtr>) {}
double SubjectMemory::match(const Look&) const { return 0; }
}
