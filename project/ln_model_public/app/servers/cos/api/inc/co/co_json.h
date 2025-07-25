#ifndef __CO_JSON_H_
#define __CO_JSON_H_

#ifdef __cplusplus
extern "C"
{
#endif
/* co_json_types: */
#define co_json_false 			    0
#define co_json_true 			    1
#define co_json_null 			    2
#define co_json_number 			    3
#define co_json_string 			    4
#define co_json_array 			    5
#define co_json_object 			    6
#define co_json_is_reference 		256
#define co_json_string_is_const 	512

/* The co_json_t structure: */
typedef struct co_json_s {
	struct co_json_s *next,*prev;	/* next/prev allow you to walk array/object chains. Alternatively, use GetArraySize/GetArrayItem/GetObjectItem */
	struct co_json_s *child;		/* An array or object item will have a child pointer pointing to a chain of the items in the array/object. */
	int type;					    /* The type of the item, as above. */
	char *valuestring;			    /* The item's string, if type==co_json_string */
	int valueint;				    /* The item's number, if type==co_json_number */
	double valuedouble;			    /* The item's number, if type==co_json_number */
	char *string;				    /* The item's name string, if this item is the child of, or is in the list of subitems of an object. */
} co_json_t;
typedef void *(*malloc_fn_t)(unsigned int sz);
typedef void (*free_fn_t)(void *ptr);
typedef struct co_json_hooks_t_s {
      malloc_fn_t malloc_fn;
      free_fn_t   free_fn;
} co_json_hooks_t;
/* Supply malloc, realloc and free functions to co_json_t*/
extern void co_json_init_hooks(co_json_hooks_t* hooks);
/* Supply a block of JSON, and this returns a co_json_tobject you can interrogate. Call co_json_delete when finished. */
extern co_json_t*co_json_parse(const char *value);
/* Render a co_json_tentity to text for transfer/storage. Free the char* when finished. */
extern char  *co_json_print(co_json_t*item);
/* Render a co_json_tentity to text for transfer/storage without any formatting. Free the char* when finished. */
extern char  *co_json_print_unformatted(co_json_t*item);
/* Render a co_json_tentity to text using a buffered strategy. prebuffer is a guess at the final size. guessing well reduces reallocation. fmt=0 gives unformatted, =1 gives formatted */
extern char *co_json_print_buffered(co_json_t*item,int prebuffer,int fmt);
/* Delete a co_json_tentity and all subentities. */
extern void   co_json_delete(co_json_t*c);
/* Returns the number of items in an array (or object). */
extern int	  co_json_get_array_size(co_json_t*array);
/* Retrieve item number "item" from array "array". Returns NULL if unsuccessful. */
extern co_json_t*co_json_get_array_item(co_json_t*array,int item);
/* Get item "string" from object. Case insensitive. */
extern co_json_t*co_json_get_object_item(co_json_t*object,const char *string);
/* For analysing failed parses. This returns a pointer to the parse error. You'll probably need to look a few chars back to make sense of it. Defined when co_json_parse() returns 0. 0 when co_json_parse() succeeds. */
extern const char *co_json_get_error_ptr(void);
/* These calls create a co_json_titem of the appropriate type. */
extern co_json_t*co_json_create_null(void);
extern co_json_t*co_json_create_true(void);
extern co_json_t*co_json_create_false(void);
extern co_json_t*co_json_create_bool(int b);
extern co_json_t*co_json_create_number(double num);
extern co_json_t*co_json_create_string(const char *string);
extern co_json_t*co_json_create_array(void);
extern co_json_t*co_json_create_object(void);
/* These utilities create an Array of count items. */
extern co_json_t*co_json_create_int_array(const int *numbers,int count);
extern co_json_t*co_json_create_float_array(const float *numbers,int count);
extern co_json_t*co_json_create_double_array(const double *numbers,int count);
extern co_json_t*co_json_create_string_array(const char **strings,int count);
/* Append item to the specified array/object. */
extern void co_json_add_item_to_array(co_json_t*array, co_json_t*item);
extern void	co_json_add_item_to_object(co_json_t*object,const char *string,co_json_t*item);
extern void	co_json_add_item_to_object_cs(co_json_t*object,const char *string,co_json_t*item);	/* Use this when string is definitely const (i.e. a literal, or as good as), and will definitely survive the co_json_tobject */
/* Append reference to item to the specified array/object. Use this when you want to add an existing co_json_tto a new co_Json, but don't want to corrupt your existing co_Json. */
extern void co_json_add_item_reference_to_array(co_json_t*array, co_json_t*item);
extern void	co_json_add_item_reference_to_object(co_json_t*object,const char *string,co_json_t*item);
/* Remove/Detatch items from Arrays/Objects. */
extern co_json_t*co_json_detach_item_from_array(co_json_t*array,int which);
extern void   co_json_delete_item_from_array(co_json_t*array,int which);
extern co_json_t*co_json_detach_item_from_object(co_json_t*object,const char *string);
extern void   co_json_delete_item_from_object(co_json_t*object,const char *string);
/* Update array items. */
extern void co_json_insert_item_in_array(co_json_t*array,int which,co_json_t*newitem);	/* Shifts pre-existing items to the right. */
extern void co_json_replace_item_in_array(co_json_t*array,int which,co_json_t*newitem);
extern void co_json_replace_item_in_object(co_json_t*object,const char *string,co_json_t*newitem);
/* Duplicate a co_json_titem */
extern co_json_t*co_json_duplicate(co_json_t*item,int recurse);
/* Duplicate will create a new, identical co_json_titem to the one you pass, in new memory that will
need to be released. With recurse!=0, it will duplicate any children connected to the item.
The item->next and ->prev pointers are always zero on return from Duplicate. */
/* ParseWithOpts allows you to require (and check) that the JSON is null terminated, and to retrieve the pointer to the final byte parsed. */
extern co_json_t*co_json_parse_with_opts(const char *value,const char **return_parse_end,int require_null_terminated);
extern void co_json_minify(char *json);
/* Macros for creating things quickly. */
#define co_json_add_null_to_object(object,name)		co_json_add_item_to_object(object, name, co_json_create_null())
#define co_json_add_true_to_object(object,name)		co_json_add_item_to_object(object, name, co_json_create_true())
#define co_json_add_false_to_object(object,name)	co_json_add_item_to_object(object, name, co_json_create_false())
#define co_json_add_bool_to_object(object,name,b)	co_json_add_item_to_object(object, name, co_json_create_bool(b))
#define co_json_add_number_to_object(object,name,n)	co_json_add_item_to_object(object, name, co_json_create_number(n))
#define co_json_add_string_to_object(object,name,s)	co_json_add_item_to_object(object, name, co_json_create_string(s))
/* When assigning an integer value, it needs to be propagated to valuedouble too. */
#define co_json_set_int_value(object,val)			((object)?(object)->valueint=(object)->valuedouble=(val):(val))
#define co_json_set_number_value(object,val)		((object)?(object)->valueint=(object)->valuedouble=(val):(val))

#ifdef __cplusplus
}
#endif

#endif