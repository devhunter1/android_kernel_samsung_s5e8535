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

#define pr_fmt(fmt) "[" KBUILD_MODNAME "] Pablo-JSON: " fmt

#include <linux/types.h>
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <linux/string.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/module.h>

#include "pablo-json.h"
#include "pablo-mem.h"
/**
  * chtoa() - Add a character at the end of a string.
  *
  * @dst:	[in]	Pointer to the null character of the string
  * @ch:	[in]	Value to be added
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the null character of the dstination string.
  */
static char *chtoa(char *dst, char ch, size_t *rem)
{
	if (*rem != 0) {
		--*rem;
		*dst = ch;
		*++dst = '\0';
	}

	return dst;
}

/**
  * atoa() - Copy a null-terminated string.
  *
  * @dst:	[in]	Destination memory block
  * @src:	[in]	Source string
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the null character of the destination string.
  */
static char *atoa(char *dst, const char *src, size_t *rem)
{
	for (; *src != '\0' && *rem != 0; ++dst, ++src, --*rem)
		*dst = *src;
	*dst = '\0';

	return dst;
}

char *pablo_json_object_open(char *dst, const char *name, size_t *rem)
{
	if (name) {
		dst = chtoa(dst, '\"', rem);
		dst = atoa(dst, name, rem);
		dst = atoa(dst, "\":{", rem);
	} else {
		dst = chtoa(dst, '{', rem);
	}

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_object_open);

char *pablo_json_object_close(char *dst, size_t *rem)
{
	if (dst[-1] == ',') {
		--dst;
		++*rem;
	}

	return atoa(dst, "},", rem);
}
EXPORT_SYMBOL_GPL(pablo_json_object_close);

char *pablo_json_end(char *dst, size_t *rem)
{
	if (',' == dst[-1]) {
		dst[-1] = '\0';
		--dst;
		++*rem;
	}

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_end);

char *pablo_json_array_open(char *dst, const char *name, size_t *rem)
{
	if (name) {
		dst = chtoa(dst, '\"', rem);
		dst = atoa(dst, name, rem);
		dst = atoa(dst, "\":[", rem);
	} else {
		dst = chtoa(dst, '[', rem);
	}

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_array_open);

char *pablo_json_array_close(char *dst, size_t *rem)
{
	if (dst[-1] == ',') {
		--dst;
		++*rem;
	}

	return atoa(dst, "],", rem);
}
EXPORT_SYMBOL_GPL(pablo_json_array_close);

/**
  * strname() - Add the name of a text property.
  * @dst:	[in]	Destination memory
  * @name:	[in]	The name of the property
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the next char. */
static char *strname(char *dst, const char *name, size_t *rem)
{
	dst = chtoa(dst, '\"', rem);

	if (name) {
		dst = atoa(dst, name, rem);
		dst = atoa(dst, "\":\"", rem);
	}

	return dst;
}

static int nibbletoch(int nibble)
{
	return "0123456789ABCDEF"[nibble % 16u];
}

/**
  * escape() - Get the escape character of a non-printable.
  * @ch:	[in]	Character source
  *
  * Return: The escape character or null character if error.
  */
static char escape(int ch)
{
	int i;
	static struct {
		char code;
		char ch;
	} const pair[] = {
		{ '\"', '\"' }, { '\\', '\\' }, { '/', '/' },  { 'b', '\b' },
		{ 'f', '\f' },	{ 'n', '\n' },	{ 'r', '\r' }, { 't', '\t' },
	};

	for (i = 0; i < sizeof pair / sizeof *pair; ++i)
		if (ch == pair[i].ch)
			return pair[i].code;

	return '\0';
}

/**
  * atoesc() - Copy a null-terminated string inserting escape characters if needed.
  *
  * @dst:	[in]	Destination memory block
  * @src:	[in]	Source string
  * @len:	[in]	Max length of source < 0 for unlimit
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the null character of the destination string.
  */
static char *atoesc(char *dst, const char *src, int len, size_t *rem)
{
	int i;
	char esc;

	for (i = 0; src[i] != '\0' && (i < len || 0 > len) && *rem != 0;
	     ++dst, ++i, --*rem) {
		if (src[i] >= ' ' && src[i] != '\"' && src[i] != '\\' && src[i] != '/') {
			*dst = src[i];
		} else {
			if (*rem != 0) {
				*dst++ = '\\';
				--*rem;
				esc = escape(src[i]);
				if (esc) {
					if (*rem != 0)
						*dst = esc;
				} else {
					if (*rem != 0) {
						--*rem;
						*dst++ = 'u';
					}
					if (*rem != 0) {
						--*rem;
						*dst++ = '0';
					}
					if (*rem != 0) {
						--*rem;
						*dst++ = '0';
					}
					if (*rem != 0) {
						--*rem;
						*dst++ = nibbletoch(src[i] / 16);
					}
					if (*rem != 0) {
						--*rem;
						*dst++ = nibbletoch(src[i]);
					}
				}
			}
		}

		if (*rem == 0)
			break;
	}

	*dst = '\0';

	return dst;
}

char *pablo_json_nstr(char *dst, const char *name, const char *val, int len, size_t *rem)
{
	dst = strname(dst, name, rem);
	dst = atoesc(dst, val, len, rem);
	dst = atoa(dst, "\",", rem);

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_nstr);

/**
  * primitivename() - Add the name of a primitive property.
  *
  * @dst:	[in]	Destination memory
  * @name:	[in]	The name of the property
  * @rem:	[in]	Pointer to remaining length of destination
  *
  * Return: A pointer to the next char.
  */
static char *primitivename(char *dst, const char *name, size_t *rem)
{
	if (!name)
		return dst;

	dst = chtoa(dst, '\"', rem);
	dst = atoa(dst, name, rem);
	dst = atoa(dst, "\":", rem);

	return dst;
}

char *pablo_json_bool(char *dst, const char *name, bool val, size_t *rem)
{
	dst = primitivename(dst, name, rem);
	dst = atoa(dst, val ? "true," : "false,", rem);

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_bool);

char *pablo_json_null(char *dst, const char *name, size_t *rem)
{
	dst = primitivename(dst, name, rem);
	dst = atoa(dst, "null,", rem);

	return dst;
}
EXPORT_SYMBOL_GPL(pablo_json_null);

#define pablo_json_num(func, type, fmt)					\
	char *func(char *dst, const char *name, type val, size_t *rem)	\
	{								\
		int digitlen;						\
									\
		dst = primitivename(dst, name, rem);			\
		digitlen = scnprintf(dst, *rem, fmt, val);		\
		*rem -= (size_t)digitlen;				\
		dst += digitlen;					\
		dst = chtoa(dst, ',', rem);				\
									\
		return dst;						\
	}

pablo_json_num(pablo_json_int, int, "%d")
EXPORT_SYMBOL_GPL(pablo_json_int);

pablo_json_num(pablo_json_uint, unsigned int, "%u")
EXPORT_SYMBOL_GPL(pablo_json_uint);

pablo_json_num(pablo_json_long, long, "%ld")
EXPORT_SYMBOL_GPL(pablo_json_long);

pablo_json_num(pablo_json_ulong, unsigned long, "%lu")
EXPORT_SYMBOL_GPL(pablo_json_ulong);

pablo_json_num(pablo_json_llong, long long, "%lld")
EXPORT_SYMBOL_GPL(pablo_json_llong);

/**
  * is_one_of_them() - Checks whether an character belongs to set.
  * @ch		[in]	Character value to be checked
  * @set	[in]	Set of characters. It is just a null-terminated string
  *
  * Return: True or false there is membership or not.
  */
static bool is_one_of_them(char ch, const char *set)
{
	while (*set != '\0')
		if (ch == *set++)
			return true;

	return false;
}

/**
  * go_while() - Increases a pointer while it points to a character
  *		 that belongs to a set.
  * @str	[in]	The initial pointer value
  * @set	[in]	Set of characters. It is just a null-terminated string
  *
  * Return: The final pointer value or null pointer if the null character was found.
  */
static char *go_while(char *str, const char *set)
{
	for (; *str != '\0'; ++str) {
		if (!is_one_of_them(*str, set))
			return str;
	}

	return NULL;
}

static const char * const blank = " \n\r\t\f";

/**
  * go_blank() - Increases a pointer while it points to a white space character.
  *
  * @str	[in]	The initial pointer value
  *
  * Return: The final pointer value or null pointer if the null character was found.
  */
static char *go_blank(char *str)
{
	return go_while(str, blank);
}

/**
  * go_digit() - Increases a pointer while it points to a decimal digit character.
  *
  * @str	[in]	The initial pointer value
  *
  * Return: The final pointer value or null pointer if the null character was found.
  */
static char *go_digit(char *str)
{
	for (; *str != '\0'; ++str) {
		if (!isdigit((int)(*str)))
			return str;
	}

	return NULL;
}

static const char * const end_of_block = "}]";

/**
  * set_to_null() - Set a char to '\0' and increase its pointer
  *		    if the char is different to '}' or ']'.
  *
  * @ch		[in]	Pointer to character
  *
  * Return: Final value pointer.
  */
static char *set_to_null(char *ch)
{
	if (!is_one_of_them(*ch, end_of_block))
		*ch++ = '\0';

	return ch;
}

static inline bool is_end_of_primitive(char ch)
{
	return ch == ',' || is_one_of_them(ch, blank) || is_one_of_them(ch, end_of_block);
}

/**
  * get_char_from_unicode() - Parse 4 characters.
  *
  * @str	[in]	Pointer to  first digit
  *
  * @Return: '?' If the four characters are hexadecimal digits. '\0' In other cases.
  */
static char get_char_from_unicode(const char *str)
{
	int i;

	for (i = 0; i < 4; ++i)
		if (!isxdigit((int)str[i]))
			return '\0';

	return '?';
}

/**
  * parse_string() - Parse a string and replace the scape characters by their meaning
  *		     characters. This parser stops when finds the character '\"'.
  *		     Then replaces '\"' by '\0'.
  *
  * @str	[in]	Pointer to first character
  *
  * Return: Pointer to first non white space after the string. If success.
  * Null pointer if any error occur.
  */
static char *parse_string(char *str)
{
	char *head = str;
	char *tail = str;
	char ch, esc;

	for (; *head; ++head, ++tail) {
		if (*head == '\"') {
			*tail = '\0';
			return ++head;
		}

		if (*head == '\\') {
			if (*++head == 'u') {
				ch = get_char_from_unicode(++head);
				if (ch == '\0')
					return NULL;

				*tail = ch;
				head += 3;
			} else {
				esc = escape(*head);
				if (esc == '\0')
					return NULL;

				*tail = esc;
			}
		} else {
			*tail = *head;
		}
	}

	return NULL;
}

/**
  * property_name() - Parse a string to get the name of a property.
  *
  * @str	[in]	Pointer to first character
  * @property	[in]	The property to assign the name
  *
  * Return: Pointer to first of property value. If success.
  * Null pointer if any error occur.
  */
static char *property_name(char *str, struct pablo_json *property)
{
	property->name = ++str;

	str = parse_string(str);
	if (!str)
		return NULL;

	str = go_blank(str);
	if (!str)
		return NULL;

	if (*str++ != ':')
		return NULL;

	return go_blank(str);
}

/**
  * string_value() - Parse a string to get the value of a property when its type is PABLO_JSON_STRING.
  *
  * @str	[in]	Pointer to first character ('\"')
  * @property	[in]	The property to assign the name
  *
  * Return: Pointer to first non white space after the string. If success.
  * Null pointer if any error occur.
  */
static char *string_value(char *str, struct pablo_json *property)
{
	++property->u.value;

	str = parse_string(++str);
	if (!str)
		return NULL;

	property->type = PABLO_JSON_STRING;

	return str;
}

/**
  * compare_string() - Compare two strings until get the null character in the second one.
  *
  * @sub	[in]	sub string
  * @main	[in]	main string
  *
  * Return: Pointer to next character. Null pointer if any error occur.
  */
static char *compare_string(char *sub, const char *main)
{
	while (*main) {
		if (*sub++ != *main++)
			return NULL;
	}

	return sub;
}

/**
  * primitive_value() - Parse a string to get a primitive value.
  * 			If the first character after the value is different of '}'
  *			or ']' is set to '\0'.
  *
  * @str	[in]	Pointer to first character.
  * @property	[in]	Property handler to set the value and the type, (true, false or null).
  * @value	[in]	String with the primitive literal.
  * @type	[in]	The code of the type. (PABLO_JSON_BOOLEAN or PABLO_JSON_NULL)
  *
  * Return: Pointer to first non white space after the string. If success.
  * Null pointer if any error occur.
  */
static char *primitive_value(char *str, struct pablo_json *property, const char *value,
		enum pablo_json_type type)
{
	str = compare_string(str, value);
	if (!str || !is_end_of_primitive(*str))
		return NULL;

	str = set_to_null(str);
	property->type = type;

	return str;
}

static char *true_value(char *str, struct pablo_json *property)
{
	return primitive_value(str, property, "true", PABLO_JSON_BOOLEAN);
}

static char *false_value(char *str, struct pablo_json *property)
{
	return primitive_value(str, property, "false", PABLO_JSON_BOOLEAN);
}

static char *null_value(char *str, struct pablo_json *property)
{
	return primitive_value(str, property, "null", PABLO_JSON_NULL);
}

static char *digit_value(char *str, struct pablo_json *property)
{
	static const char *llong_min = "-9223372036854775808";
	static const char *llong_max = "9223372036854775807";
	const char *value;
	bool negative;
	unsigned int maxdigits;
	unsigned int len;

	if (*str == '-')
		++str;

	if (!isdigit((int)(*str)))
		return NULL;

	if (*str != '0') {
		str = go_digit(str);
		if (!str)
			return NULL;
	} else if (isdigit((int)(*++str))) {
		return NULL;
	}

	if (*str == '.' || *str == 'e' || *str == 'E')
		return NULL;

	if (!is_end_of_primitive(*str))
		return NULL;

	value = property->u.value;
	negative = (*value == '-');
	maxdigits = (negative ? sizeof(llong_min) : sizeof(llong_max)) - 1;
	len = (unsigned int)(str - value);

	if (len > maxdigits)
		return NULL;

	if (len == maxdigits) {
		const char * const threshold = negative ? llong_min : llong_max;
		const char tmp = *str;

		*str = '\0';
		if (strcmp(threshold, value) < 0)
			return NULL;
		*str = tmp;
	}
	property->type = PABLO_JSON_LLONG;

	str = set_to_null(str);

	return str;
}

/** add_property() - Add a property to a JSON object or array.
  *
  * @pj		[in]	The handler of the JSON object or array
  * @property	[in]	The handler of the property to be added
  */
static void add_property(struct pablo_json *pj, struct pablo_json *property)
{
	property->sibling = NULL;

	if (!pj->u.c.child) {
		pj->u.c.child = property;
		pj->u.c.last_child = property;
	} else {
		pj->u.c.last_child->sibling = property;
		pj->u.c.last_child = property;
	}
}

/**
  * parse_object() - Parse a string to get a json object value.
  *
  * @str	[in]	Pointer to first character
  * @obj	[in]	The handler of the JSON root object or array
  * @pool	[in]	The handler of a json pool for creating json instances
  *
  * Return: Pointer to first character after the value. If success.
  * Null pointer if any error occur.
  */
static char *parse_object(char *str, struct pablo_json *pj, struct pablo_json_pool *pool)
{
	struct pablo_json *parent, *property;
	char endchar;

	pj->type = *str == '{' ? PABLO_JSON_OBJ : PABLO_JSON_ARRAY;
	pj->u.c.child = NULL;
	pj->sibling = NULL;
	str++;

	for (;;) {
		str = go_blank(str);
		if (!str)
			return NULL;

		if (*str == ',') {
			++str;
			continue;
		}

		endchar = (pj->type == PABLO_JSON_OBJ) ? '}' : ']';
		if (*str == endchar) {
			*str = '\0';
			parent = pj->sibling;

			if (!parent)
				return ++str;

			pj->sibling = NULL;
			pj = parent;
			++str;

			continue;
		}

		property = pool->alloc(pool);
		if (!property)
			return NULL;

		if (pj->type != PABLO_JSON_ARRAY) {
			if (*str != '\"')
				return NULL;

			str = property_name(str, property);
			if (!str)
				return NULL;
		} else {
			property->name = NULL;
		}

		add_property(pj, property);
		property->u.value = str;
		property->pool = pool;

		switch (*str) {
		case '{':
			property->type = PABLO_JSON_OBJ;
			property->u.c.child = NULL;
			property->sibling = pj;
			pj = property;
			++str;
			break;
		case '[':
			property->type = PABLO_JSON_ARRAY;
			property->u.c.child = NULL;
			property->sibling = pj;
			pj = property;
			++str;
			break;
		case '\"':
			str = string_value(str, property);
			break;
		case 't':
			str = true_value(str, property);
			break;
		case 'f':
			str = false_value(str, property);
			break;
		case 'n':
			str = null_value(str, property);
			break;
		default:
			str = digit_value(str, property);
			break;
		}

		if (!str)
			return NULL;
	}
}

/** pool_alloc() - Create an instance of a json from a pool.
  *
  * @pool	[in]	The reference of the pool
  *
  * Return: The handler of the new instance if success.
  * Null pointer if the pool was empty.
  */
static struct pablo_json *pool_alloc(struct pablo_json_pool *pool)
{
	if (pool->count >= pool->max)
		return NULL;

	return pool->mem + pool->count++;
}

struct pablo_json *pablo_json_create(char *json_str, unsigned int max)
{
	struct pablo_json_pool *pool;
	struct pablo_json *root;
	char *str = go_blank(json_str);

	if (!str || (*str != '{' && *str != '['))
		return ERR_PTR(-EINVAL);

	pool = pablo_zalloc(sizeof(*pool) + sizeof(pool->mem[0]) * max, GFP_KERNEL);
	if (!pool)
		return ERR_PTR(-ENOMEM);

	pool->alloc = pool_alloc;
	pool->max = max;

	pool->count = 1;
	root = &pool->mem[0];
	root->name = NULL;
	root->pool = pool;

	str = parse_object(str, root, pool);
	if (!str)
		return ERR_PTR(-EINVAL);

	return root;
}
EXPORT_SYMBOL(pablo_json_create);

void pablo_json_destroy(struct pablo_json *pj)
{
	struct pablo_json_pool *pool = pj->pool;

	pablo_free(pool);
}
EXPORT_SYMBOL(pablo_json_destroy);

struct pablo_json *pablo_json_get_property(struct pablo_json *pj, const char *property)
{
	struct pablo_json *sibling;

	for (sibling = pj->u.c.child; sibling; sibling = sibling->sibling) {
		if (sibling->name && !strcmp(sibling->name, property))
			return sibling;
	}

	return NULL;
}
EXPORT_SYMBOL(pablo_json_get_property);

char *pablo_json_get_property_value(struct pablo_json *pj, const char *property)
{
	struct pablo_json *field = pablo_json_get_property(pj, property);
	enum pablo_json_type type;

	if (field) {
		type = pablo_json_get_type(field);
		if (type <= PABLO_JSON_ARRAY)
			return NULL;

		return pablo_json_get_value(field);
	}

	return NULL;
}
EXPORT_SYMBOL(pablo_json_get_property_value);

long long pablo_json_get_property_llong(struct pablo_json *pj, const char *property)
{
	struct pablo_json *field = pablo_json_get_property(pj, property);
	enum pablo_json_type type;

	if (field) {
		type = pablo_json_get_type(field);
		if (type != PABLO_JSON_LLONG)
			return 0;

		return pablo_json_get_llong(field);
	}

	return 0;
}
EXPORT_SYMBOL(pablo_json_get_property_llong);

#define pr_info_with_tab(count, fmt, ...)		\
	do {						\
		int i;					\
							\
		if (count > 0) {			\
			pr_info("\t");			\
			for (i = 1; i < count; i++)	\
				pr_cont("\t");		\
			pr_cont(fmt, ##__VA_ARGS__);	\
		} else {				\
			pr_info(fmt, ##__VA_ARGS__);	\
		}					\
	} while (0)

void pablo_json_dump(struct pablo_json *pj)
{
	enum pablo_json_type type = pablo_json_get_type(pj);
	static unsigned int depth;
	struct pablo_json *c;
	enum pablo_json_type ctype;
	char *name, *value;

	if (type != PABLO_JSON_OBJ && type != PABLO_JSON_ARRAY) {
		pr_err("it's not Pablo json object or array\n");
		return;
	}

	pr_info_with_tab(depth, "%s", type == PABLO_JSON_OBJ ? " {" : " [");
	depth++;

	for (c = pablo_json_get_child(pj); c; c = pablo_json_get_sibling(c)) {
		ctype = pablo_json_get_type(c);
		name = pablo_json_get_name(c);
		if (name)
			pr_info_with_tab(depth, " \"%s\": ", name);

		if (ctype == PABLO_JSON_OBJ || ctype == PABLO_JSON_ARRAY) {
			pablo_json_dump(c);
		} else {
			value = pablo_json_get_value(c);
			if (value) {
				if (pablo_json_get_type(c) == PABLO_JSON_STRING)
					pr_cont("\"%s\"", value);
				else
					pr_cont("%s", value);
			}

			if (pablo_json_get_sibling(c))
				pr_cont(",");
		}
	}

	depth--;
	pr_info_with_tab(depth, "%s", type == PABLO_JSON_OBJ ? " }" : " ]");
}
EXPORT_SYMBOL(pablo_json_dump);

MODULE_LICENSE("GPL v2");
