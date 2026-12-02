# anari

Python bindings for [ANARI](https://www.khronos.org/anari/), the Khronos
Group's vendor-neutral API for 3D rendering, from the
[ANARI-SDK](https://github.com/KhronosGroup/ANARI-SDK).

This package contains the ANARI frontend library, its Python bindings, and the
`sink` and `debug` devices. To render anything you also need a device:

```
pip install "anari[helide]"      # CPU ray tracer (Embree)
pip install "anari[helide_gpu]"  # GPU rasterizer (SDL3 GPU)
pip install "anari[all]"         # both
```

Devices are separate packages: [`helide`](https://pypi.org/project/helide/) and
[`helide-gpu`](https://pypi.org/project/helide-gpu/). Other vendors' devices
are listed in the
[ANARI-SDK README](https://github.com/KhronosGroup/ANARI-SDK#anari-devices).

## Usage

The bindings are object-based: `anariFooBar(device, object, ...)` in the C API
is `object.fooBar(...)` here. Objects are reference counted automatically, so
there are no explicit retain/release calls. Importing a device package gives
you a `newDevice` function that loads that device:

```python
import anari
import helide as backend
import numpy as np

device = backend.newDevice()

vertex = np.array([-1, -1, 3,  -1, 1, 3,  1, -1, 3], dtype=np.float32)

mesh = device.newGeometry('triangle')
mesh.setParameterArray1D('vertex.position', anari.FLOAT32_VEC3, vertex)
mesh.commitParameters()

material = device.newMaterial('matte')
material.commitParameters()

surface = device.newSurface()
surface.setParameter('geometry', anari.GEOMETRY, mesh)
surface.setParameter('material', anari.MATERIAL, material)
surface.commitParameters()

world = device.newWorld()
world.setParameterArray1D('surface', anari.SURFACE, [surface])
world.commitParameters()

camera = device.newCamera('perspective')
camera.setParameter('position', anari.FLOAT32_VEC3, [0, 0, 0])
camera.setParameter('direction', anari.FLOAT32_VEC3, [0, 0, 1])
camera.commitParameters()

renderer = device.newRenderer('default')
renderer.commitParameters()

frame = device.newFrame()
frame.setParameter('size', anari.UINT32_VEC2, [512, 512])
frame.setParameter('channel.color', anari.DATA_TYPE, anari.FLOAT32_VEC4)
frame.setParameter('world', anari.WORLD, world)
frame.setParameter('camera', anari.CAMERA, camera)
frame.setParameter('renderer', anari.RENDERER, renderer)
frame.commitParameters()

frame.renderFrame()
frame.frameReady(anari.WAIT)
pixels = frame.channelAsNdarray('channel.color')  # (512, 512, 4) float32
```

As in the C API, changes to an object take effect when you call
`commitParameters()`.

A complete, runnable example (with a light, vertex colors and a plot of the
result) is
[`examples/python/anari_tutorial_device.py`](https://github.com/KhronosGroup/ANARI-SDK/blob/main/examples/python/anari_tutorial_device.py).

### Devices installed on the system

`anari.loadLibrary('name')` loads a device the way the C API's
`anariLoadLibrary` does, so it finds devices installed on the system (or named
by `ANARI_LIBRARY`) but not devices installed as Python packages; use the
package's own `newDevice` for those. The `sink` and `debug` devices ship in
this package:

```python
device = anari.loadLibrary('sink').newDevice('default')
```

## Building devices against this package

The wheel includes the ANARI SDK. To build a device against it:

```
cmake -Danari_DIR="$(python -m anari --cmake-dir)" ...
```

## More

- [Python bindings and packaging](https://github.com/KhronosGroup/ANARI-SDK/blob/main/python_bindings.md),
  including how to package your own device as a wheel
- [ANARI-SDK on GitHub](https://github.com/KhronosGroup/ANARI-SDK)
- [Report an issue](https://github.com/KhronosGroup/ANARI-SDK/issues)
- [ANARI specification](https://registry.khronos.org/ANARI/)

Licensed under Apache-2.0.
