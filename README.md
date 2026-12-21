Build and test:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The first configure downloads GoogleTest, so you need internet access. 
