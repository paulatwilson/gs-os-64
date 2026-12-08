/* decimals: libgs's printf decimals and strtod, shown in GS/OS
 * (make test-decimals). Only standard C, so the same file built on the
 * Mac, with the Mac's own C library, gives the output GS/OS must match:
 * build/decimals.expected. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    static const double values[] = {
        0.1 + 0.2, 1.0, -2.5, 1e21, 1e-7, 123456789.125, 6.02214076e23, 5e-324, 1.0 / 3,
    };
    static const char *const formats[] = { "%g", "%.17g", "%e", "%.3f", "%10.2f|" };
    for (size_t f = 0; f < sizeof(formats) / sizeof(formats[0]); f++) {
        printf("%-8s", formats[f]);
        for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
            printf(" ");
            printf(formats[f], values[i]);
        }
        printf("\n");
    }
    static const char *const texts[] = { "0.1", "8.3e26", "2.4703282292062328e-324", "1e400", "-0", "3.25xyz" };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); i++) {
        char *end;
        double d = strtod(texts[i], &end);
        unsigned long long bits;
        memcpy(&bits, &d, sizeof bits);
        printf("strtod(\"%s\") = %.17g, bits %llx, read %d\n", texts[i], d, bits, (int)(end - texts[i]));
    }
    printf("%.*s and %.3s\n", 4, "Tinkerer", "GS/OS");
    return 0;
}
