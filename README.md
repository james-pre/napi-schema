# napi-schema

Header-only schemas for validating and converting JavaScript values into C++ types with [node-addon-api](https://github.com/nodejs/node-addon-api).

Requires C++20 and node-addon-api's C++ exceptions (`NODE_ADDON_API_CPP_EXCEPTIONS`).

## Installation

Add the repository as a submodule:

```sh
git submodule add https://github.com/james-pre/napi-schema deps/napi-schema
```

Then link the interface target from your `CMakeLists.txt`:

```cmake
add_subdirectory(deps/napi-schema)
target_link_libraries(${PROJECT_NAME} PRIVATE napi-schema)
```

## Usage

```cpp
#include <napi-schema.hxx>

struct DuckOptions
{
	bool canQuack;
	std::optional<double> waddleSpeed;
};

static const auto DuckOptionsSchema = schema::object<DuckOptions>({
	schema::field<&DuckOptions::canQuack>("canQuack", schema::boolean().defaultTo(false)),
	schema::field<&DuckOptions::waddleSpeed>("waddleSpeed", schema::number().optional()),
});

Napi::Value Clone(const Napi::CallbackInfo &args)
{
	DuckOptions options = DuckOptionsSchema.parse(args[1]);
	// ...
}
```

Each schema type also has its own header under `napi-schema/`, such as `<napi-schema/object.hxx>`.

Parse errors are thrown as a JS `TypeError` naming the path of the offending value, such as `$.waddleSpeed must be a number, got string`.
