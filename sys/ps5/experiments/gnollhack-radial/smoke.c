#include <assert.h>

extern int nh_radial_probe(double x, double y);

int
main(void)
{
    assert(nh_radial_probe(0.0, 0.0) == -1);
    assert(nh_radial_probe(0.0, -1.0) == 0);
    assert(nh_radial_probe(1.0, 0.0) == 2);
    assert(nh_radial_probe(0.0, 1.0) == 4);
    assert(nh_radial_probe(-1.0, 0.0) == 6);
    return 0;
}
