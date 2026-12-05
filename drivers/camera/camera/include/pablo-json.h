// SPDX-License-Identifier: GPL-2.0
/*
 * Samsung Exynos SoC series Pablo driver
 *
 * Copyright (c) 2023 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#ifndef PABLO_JSON_H
#define PABLO_JSON_H

/**
  * pablo_json_object_open() - Open a JSON object in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the new end of JSON under construction.
  */
char *pablo_json_object_open(char *dst, const char *name, size_t *rem);

/**
  * pablo_json_object_close() - Close a JSON object in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_object_close(char *dst, size_t *rem);

/**
  * pablo_json_end() - Used to finish the root JSON object.
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_end(char *dst, size_t *rem);

/**
  * pablo_json_array_open() - Open an array in a JSON string.
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_array_open(char *dst, const char *name, size_t *rem);

/**
  * pablo_json_array_close() - Close an array in a JSON string.
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_array_close(char *dst, size_t *rem);

/**
  * pablo_json_nstr() - Add a text property in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @val:	[in]	A valid null-terminated string with the val
  *			Backslash escapes will be added for special characters
  * @len:	[in]	Max length of source < 0 for unlimit
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_nstr(char *dst, const char *name, const char *val, int len, size_t *rem);

/**
  * pablo_json_str() - Add a text property in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @val:	[in]	A valid null-terminated string with the val
  *			Backslash escapes will be added for special characters
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
static inline char *pablo_json_str(char *dst, const char *name, const char *val, size_t *rem)
{
	return pablo_json_nstr(dst, name, val, -1, rem);
}

/**
  * pablo_json_bool() - Add a boolean property in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @val:	[in]	A valid boolean value
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_bool(char *dst, const char *name, bool val, size_t *rem);

/**
  * pablo_json_null() - Add a null property in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_null(char *dst, const char *name, size_t *rem);

/**
  * pablo_json_TYPE() - Add an each type property in a JSON string.
  *
  * @dst:	[in]	Pointer to the end of JSON under construction
  * @name:	[in]	Pointer to null-terminated string or null for unnamed
  * @val:	[in]	A valid value for each type
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A Pointer to the new end of JSON under construction.
  */
char *pablo_json_int(char *dst, const char *name, int val, size_t *rem);
char *pablo_json_uint(char *dst, const char *name, unsigned int val, size_t *rem);
char *pablo_json_long(char *dst, const char *name, long val, size_t *rem);
char *pablo_json_ulong(char *dst, const char *name, unsigned long val, size_t *rem);
char *pablo_json_llong(char *dst, const char *name, long long val, size_t *rem);

enum pablo_json_type {
	PABLO_JSON_OBJ,
	PABLO_JSON_ARRAY,
	PABLO_JSON_STRING,
	PABLO_JSON_BOOLEAN,
	PABLO_JSON_LLONG,
	PABLO_JSON_NULL,
};

struct pablo_json {
	struct pablo_json *sibling;
	char *name;
	union {
		char *value;
		struct {
			struct pablo_json *child;
			struct pablo_json *last_child;
		} c;
	} u;
	enum pablo_json_type type;
	struct pablo_json_pool *pool;
};

struct pablo_json_pool {
	struct pablo_json *(*alloc)(struct pablo_json_pool *pool);

	unsigned int count;
	unsigned int max;
	/* A root is always mem[0] */
	struct pablo_json mem[];
};

/**
  * pablo_json_create() - Parse a string to get a json.
  *
  * @json_str	[in]	String pointer with a JSON object. It will be modified
  * @max	[in]	Number of elements for memory allocation
  *
  * Return: Null pointer if any was wrong in the parse process.
  * If the parser process was successfully a valid handler of a json.
  *
  * This property is always unnamed and its type is PABLO_JSON_OBJ.
  */
struct pablo_json *pablo_json_create(char *json_str, unsigned int max);

/**
  * pablo_json_destroy() - Release all resources of the pool for a JSON object.
  *
  * @pj		[in]	Any JSON object base on the pool
  *
  * Return: Null pointer if any was wrong in the parse process.
  * If the parser process was successfully a valid handler of a json.
  *
  * This property is always unnamed and its type is PABLO_JSON_OBJ.
  */
void pablo_json_destroy(struct pablo_json *pj);

/**
  * pablo_json_get_name() - Get the name of a json property.
  *
  * @property	[in]	A valid handler of a json property
  *
  * Return: Pointer to null-terminated if property has name.
  * Null pointer if the property is unnamed.
  */
static inline char *pablo_json_get_name(struct pablo_json *property)
{
	return property->name;
}

/**
  * pablo_json_get_value() - Get the value of a json property.
  * The type of property cannot be PABLO_JSON_OBJ or PABLO_JSON_ARRAY.
  *
  * @property	[in]	A valid handler of a json property
  *
  * Return: Pointer to null-terminated string with the value.
  */
static inline char *pablo_json_get_value(struct pablo_json *property)
{
	return property->u.value;
}

static inline enum pablo_json_type pablo_json_get_type(struct pablo_json *property)
{
	return property->type;
}

static inline struct pablo_json *pablo_json_get_sibling(struct pablo_json *property)
{
	return property->sibling;
}

/**
  * pablo_json_get_property() - Search a property by its name in a JSON object.
  *
  * @pj		[in]	A valid handler of a json object. Its type must be PABLO_JSON_OBJ
  * @property	[in]	The name of property to get
  *
  * Return: The handler of the json property if found.
  * Null pointer if not found.
  */
struct pablo_json *pablo_json_get_property(struct pablo_json *pj, const char *property);

/**
  * pablo_json_get_property_value() - Search a property by its name in a JSON object
  * 				      and return its value.
  *
  * @pj		[in]	A valid handler of a json object. Its type must be PABLO_JSON_OBJ
  * @property	[in]	The name of property to get
  *
  * Return: If found a pointer to null-terminated string with the value.
  * Null pointer if not found or it is an array or an object.
  */
char *pablo_json_get_property_value(struct pablo_json *pj, const char *property);

/**
 * pablo_json_get_property_llong() - Search a property by its name in a JSON object
 *				      and return its long long value.
 *
 * @pj		[in]	A valid handler of a json object. Its type must be PABLO_JSON_OBJ
 * @property	[in]	The name of property to get
 *
 * Return: The long long value of the property if found and it's a numeric type.
 * 0 if not found or it is an array or an object.
 */
long long pablo_json_get_property_llong(struct pablo_json *pj, const char *property);

/**
  * pablo_json_get_child() - Get the first property of a JSON object or array.
  *
  * @json	[in]	A valid handler of a json property
  *			Its type must be PABLO_JSON_OBJ or PABLO_JSON_ARRAY
  *
  * Return: The handler of the first property if there is.
  * Null pointer if the json object has not properties.
  */
static inline struct pablo_json *pablo_json_get_child(struct pablo_json *pj)
{
	return pj->u.c.child;
}

/**
  * pablo_json_get_bool() - Get the value of a json boolean property.
  *
  * @property	[in]	A valid handler of a json object. Its type must be PABLO_JSON_BOOLEAN
  *
  * Return: The boolean value.
  */
static inline bool pablo_json_get_bool(const struct pablo_json *property)
{
	return *property->u.value == 't';
}

/**
  * pablo_json_get_llong() - Get the value of a json integer property.
  *
  * @property:	[in]	A valid handler of a json object. Its type must be PABLO_JSON_LLONG
  *
  * Return: The long long value.
  */
static inline long long pablo_json_get_llong(const struct pablo_json *property)
{
	long long res;

	if (kstrtoll(property->u.value, 0, &res))
		return 0;

	return res;
}

/**
  * pablo_json_dump() - dump the value of a json object or array
  *
  * @pj:	[in]	The handler of the json object or array
  */
void pablo_json_dump(struct pablo_json *pj);

#endif /* PABLO_JSON_H */
