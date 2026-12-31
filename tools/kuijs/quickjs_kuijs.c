// quickjs-ng's quickjs.c, with kuijs's look into its closures: built in
// its place (cmake/QuickJS.cmake; tools/export_sources.py's), so kuijs
// (KUIJS_CLOSURES) can tell a component's props unchanged when they hold
// functions made again each render (inline handlers) that would do the
// same: the same code, closing over the same values.
#include "quickjs.c"

// a and b the same closure as kuijs's renders go: true (the same function,
// or the same code over the same captured values, Object.is's), false (not
// closures of the same code, or a capture not yet initialized), or the
// captures that differ, as [a's, b's, a's, b's, ...] (for kuijs to compare
// as props)
JSValue kuijs_closures_compare(JSContext * ctx, JSValueConst a, JSValueConst b)
{
    if (JS_VALUE_GET_TAG(a) != JS_TAG_OBJECT || JS_VALUE_GET_TAG(b) != JS_TAG_OBJECT) return JS_FALSE;
    JSObject * const pa = JS_VALUE_GET_OBJ(a);
    JSObject * const pb = JS_VALUE_GET_OBJ(b);
    if (pa == pb) return JS_TRUE;
    if (pa->class_id != JS_CLASS_BYTECODE_FUNCTION || pb->class_id != JS_CLASS_BYTECODE_FUNCTION) return JS_FALSE;
    JSFunctionBytecode * const f = pa->u.func.function_bytecode;
    if (f != pb->u.func.function_bytecode || pa->u.func.home_object != pb->u.func.home_object) return JS_FALSE;
    JSValue out = JS_UNDEFINED;
    uint32_t n = 0;
    for (int i = 0; i < f->closure_var_count; i++)
    {
        JSVarRef * const ra = pa->u.func.var_refs[i];
        JSVarRef * const rb = pb->u.func.var_refs[i];
        if (ra == rb) continue;
        if (ra == NULL || rb == NULL) goto differ;
        JSValueConst va = *ra->pvalue, vb = *rb->pvalue;
        if (JS_VALUE_GET_TAG(va) == JS_TAG_UNINITIALIZED || JS_VALUE_GET_TAG(vb) == JS_TAG_UNINITIALIZED) goto differ;
        if (js_same_value(ctx, va, vb)) continue;
        if (JS_IsUndefined(out))
        {
            out = JS_NewArray(ctx);
            if (JS_IsException(out)) return out;
        }
        JS_SetPropertyUint32(ctx, out, n++, js_dup(va));
        JS_SetPropertyUint32(ctx, out, n++, js_dup(vb));
    }
    return n > 0 ? out : JS_TRUE;
differ:
    JS_FreeValue(ctx, out);
    return JS_FALSE;
}
