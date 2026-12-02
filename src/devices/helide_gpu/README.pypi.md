# helide-gpu

The `helide_gpu` ANARI device for the
[`anari`](https://pypi.org/project/anari/) Python bindings: an in-progress GPU
rasterizer built on SDL3's GPU API.

```
pip install "anari[helide_gpu]"
```

```python
import helide_gpu

device = helide_gpu.newDevice()
```

See the
[device's README](https://github.com/KhronosGroup/ANARI-SDK/blob/main/src/devices/helide_gpu/README.md)
for what it supports, and the
[`anari` package](https://pypi.org/project/anari/) for how to use the bindings.
