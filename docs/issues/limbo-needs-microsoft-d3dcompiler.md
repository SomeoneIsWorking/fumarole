# LIMBO stops on a pixel shader error with Wine's own shader compiler

Status: open.

Seen 2026-12-24 on Fedora (wine-staging 11.23, a new scratch prefix, `wine_run 48000`, run `20261224-212514`): past
Steam, LIMBO (48000, Windows build) shows a message box, "Pixel shader error: <anonymous>:19:20: E5000: syntax error,
unexpected ';'", and goes no further. Expected: its title screen.

## Cause

`limbo.exe` compiles its shaders at start through `d3dx9_43.dll`. In a new prefix that and `d3dcompiler_43.dll` are
Wine's own, whose HLSL compiler rejects one of the shaders. With Microsoft's two files in `syswow64` and
`--dll-overrides "d3dx9_43,d3dcompiler_43=n,b"` the same build reaches its title screen (run `20261224-212909`).

The shader is a post-processing one (`PostProcessPS`) whose sampler has `MinFilter = linear;` on line 19. The smallest
that fails, `ps_2_0` or `ps_3_0`:

```hlsl
sampler2D s = sampler_state { MinFilter = linear; };
float4 main(float2 t : TEXCOORD0) : COLOR0 { return tex2D(s, t); }
```

`= point` fails the same way; `Linear`, `LINEAR`, `Point` and `none` compile. The owner is vkd3d-shader: `hlsl.l`
returns `KW_LINEAR` and `KW_POINT` for the lower-case words, the interpolation modifiers, and `hlsl.y` has no rule
for them as a value in a state block. vkd3d's master (3d463080, 2026-12-10) has the same gap. Two of LIMBO's shaders
use the words, this one and `data/shaders/WaterEffect.ps`; both compile once they are capitalised, and no other shader
fails.

The game also brings `DirectX_Redist/DXSETUP.exe`, which nothing in its depot or app info names. With the compiler
fixed it is not needed.

## Left

- The fix in the Wine fork's vkd3d: in a state block, `primary_expr` takes `KW_LINEAR` and `KW_POINT` as the constants
  `linear` and `point`, as it takes an identifier.
- LIMBO started on that Wine without Microsoft's files.

## Fixed in the Wine for Android fork (2026-12-24)

`hlsl.y` takes the two lower-case words as filter names inside a state block (openSU's Wine fork, branch `android`,
"vkd3d-shader/hlsl: Accept lower-case linear and point as state block values"). The minimal shader compiles with
`linear` and `point` as `ps_3_0`, a parameter's `linear` modifier still does, and `linear` used as a value elsewhere is
an error. Left: LIMBO itself on that Wine, and the same change in the Wine used on PCs and Macs.
