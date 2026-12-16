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
	std::variant<std::string, std::vector<std::string>> name;
};

static const auto DuckOptionsSchema = schema::object<DuckOptions>({
	schema::field<&DuckOptions::canQuack>("canQuack", schema::boolean().defaultTo(false)),
	schema::field<&DuckOptions::waddleSpeed>("waddleSpeed", schema::number().optional()),
	schema::field<&DuckOptions::name>("name", schema::variant(schema::string(), schema::array(schema::string()))),
});

Napi::Value Clone(const Napi::CallbackInfo &args)
{
	DuckOptions options = DuckOptionsSchema.parse(args[1]);
	// ...
}
```

Each schema type also has its own header under `napi-schema/`, such as `<napi-schema/object.hxx>`.

Parse errors are thrown as a JS `TypeError` naming the path of the offending value, such as `$.waddleSpeed must be a number, got string`.

## Annotations

With C++26 reflection (GCC 16 with `-std=c++26 -freflection`), schemas can be declared as annotations on the struct itself:

```cpp
struct [[=schema::object().loose()]] DuckOptions
{
	[[=schema::boolean().defaultTo(false)]] bool canQuack;
	[[=schema::number().optional()]] std::optional<double> waddleSpeed;
	[[=schema::variant(schema::string(), schema::array(schema::string()))]] std::variant<std::string, std::vector<std::string>> name;
	[[=schema::string()]] std::string cmp = "eq";
	[[=schema::array(schema::object<DuckOptions>()).optional()]] std::optional<std::vector<DuckOptions>> ducklings;
};

DuckOptions options = schema::parse<DuckOptions>(args[1]);
```

Only annotated members are parsed, using the member's name as the key. A missing value keeps the member's default member initializer if it has one. The struct annotation is optional and sets the defaults for `schema::object<T>()`, which can be overridden with `.coerce()`, `.strict()` and `.loose()`.

Annotation values must be structural types, so `defaultTo` only works with values such as numbers and booleans; use a default member initializer for strings and containers.

Errors from `schema::parse<T>` and `schema::object<T>().parse` start with the struct's name instead of `$`, such as `DuckOptions.waddleSpeed must be a number, got string`.
