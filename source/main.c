// NSMBW-3DS skeleton — first boot test.
//
// Proves the whole dev loop works end to end: devkitPro toolchain compiles
// and links against libctru, 3dsxtool packages the result, and Azahar boots
// it. Nothing game-related lives here yet; this is the hello-world the plan
// (T3) asks for before any real code.
#include <3ds.h>
#include <stdio.h>

int main(void)
{
    gfxInitDefault();
    consoleInit(GFX_TOP, NULL);

    printf("\n  NSMBW-3DS skeleton\n");
    printf("  boot OK - toolchain + Azahar loop verified\n\n");
    printf("  press START to exit\n");

    while (aptMainLoop())
    {
        hidScanInput();
        if (hidKeysDown() & KEY_START)
            break;
    }

    gfxExit();
    return 0;
}