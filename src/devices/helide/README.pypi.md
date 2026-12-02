# helide

The `helide` ANARI device for the
[`anari`](https://pypi.org/project/anari/) Python bindings: a minimal CPU ray
tracer built on [Embree](https://www.embree.org/).

```
pip install "anari[helide]"
```

```python
import helide

device = helide.newDevice()
```

See the
[device's README](https://github.com/KhronosGroup/ANARI-SDK/blob/main/src/devices/helide/README.md)
for what it supports, and the
[`anari` package](https://pypi.org/project/anari/) for how to use the bindings.
