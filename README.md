Build and test:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The first configure downloads GoogleTest, so you need internet access. At the start, some
`BlockingQueue` tests fail: that is expected. They turn green while we fill in the TODOs.
