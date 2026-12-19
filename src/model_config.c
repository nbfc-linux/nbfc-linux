#include "model_config.h"

#include "nbfc.h"
#include "log.h"
#include "lua_bindings.h"
#include "macros.h"
#include "memory.h"
#include "buffer.h"
#include "nxjson_utils.h"
#include "file_utils.h"

#include <assert.h>  // assert
#include <string.h>  // strcmp, strlen, memcpy
#include <stdbool.h> // bool
#include <limits.h>  // INT_MIN, INT_MAX, INT8_MIN, INT8_MAX, ...
#include <linux/limits.h>

static inline Error bool_FromJson(bool* out, const nx_json* node) {
  if (node->type == NX_JSON_BOOL) {
    *out = node->val.u;
    return err_success();
  }
  return err_string("Not a bool");
}

static inline Error int_FromJson(int* out, const nx_json* node) {
  if (node->type == NX_JSON_INTEGER) {
    if (node->val.i < INT_MIN || node->val.i > INT_MAX)
      return err_stringf("Value not in range (%d - %d): %ld", INT_MIN, INT_MAX, node->val.i);
    *out = (int) node->val.i;
    return err_success();
  }
  return err_string("Not an integer");
}

static inline Error int8_t_FromJson(int8_t* out, const nx_json* node) {
  int val; // NOLINT
  Error e = int_FromJson(&val, node);
  e_check();
  if (val < INT8_MIN || val > INT8_MAX)
    return err_stringf("Value not in range (%d - %d): %ld", INT8_MIN, INT8_MAX, (long) val);
  *out = (int8_t) val;
  return err_success();
}

static inline Error uint8_t_FromJson(uint8_t* out, const nx_json* node) {
  int val; // NOLINT
  Error e = int_FromJson(&val, node);
  e_check();
  if (val < 0 || val > UINT8_MAX)
    return err_stringf("Value not in range (%d - %d): %ld", 0, UINT8_MAX, (long) val);
  *out = (uint8_t) val;
  return err_success();
}

static inline Error int16_t_FromJson(int16_t* out, const nx_json* node) {
  int val; // NOLINT
  Error e = int_FromJson(&val, node);
  e_check();
  if (val < INT16_MIN || val > INT16_MAX)
    return err_stringf("Value not in range (%d - %d): %ld", INT16_MIN, INT16_MAX, (long) val);
  *out = (int16_t) val;
  return err_success();
}

static inline Error uint16_t_FromJson(uint16_t* out, const nx_json* node) {
  int val; // NOLINT
  Error e = int_FromJson(&val, node);
  e_check();
  if (val < 0 || val > UINT16_MAX)
    return err_stringf("Value not in range (%d - %d): %ld", 0, UINT16_MAX, (long) val);
  *out = (uint16_t) val;
  return err_success();
}

static inline Error double_FromJson(double* out, const nx_json* node) {
  if (node->type == NX_JSON_INTEGER) {
    *out = (double) node->val.i;
    return err_success();
  }
  if (node->type == NX_JSON_DOUBLE) {
    *out = node->val.dbl;
    return err_success();
  }
  return err_string("Not a double");
}

static inline Error float_FromJson(float* out, const nx_json* json) {
  double val; // NOLINT
  Error e = double_FromJson(&val, json);
  if (! e)
    *out = (float) val;
  return e;
}

static inline Error str_FromJson(const char** out, const nx_json* json) {
  Error e = nx_json_get_str(out, json);
  e_check();
  *out = Mem_Strdup(*out);
  return err_success();
}

static Error RegisterWriteMode_FromJson(RegisterWriteMode* out, const nx_json* json) {
  const char* s; // NOLINT
  Error e = nx_json_get_str(&s, json);
  if (e) return e;
  else if (!strcmp(s, "Set"))  *out = RegisterWriteMode_Set;
  else if (!strcmp(s, "And"))  *out = RegisterWriteMode_And;
  else if (!strcmp(s, "Or"))   *out = RegisterWriteMode_Or;
  else if (!strcmp(s, "Call")) *out = RegisterWriteMode_Call;
  else if (!strcmp(s, "Lua"))  *out = RegisterWriteMode_Lua;
  else return err_stringf("Invalid value for %s: %s", "RegisterWriteMode", s);
  return e;
}

static Error RegisterWriteOccasion_FromJson(RegisterWriteOccasion* out, const nx_json* json) {
  const char* s; // NOLINT
  Error e = nx_json_get_str(&s, json);
  if (e) return e;
  else if (!strcmp(s, "OnWriteFanSpeed"))  *out = RegisterWriteOccasion_OnWriteFanSpeed;
  else if (!strcmp(s, "OnInitialization")) *out = RegisterWriteOccasion_OnInitialization;
  else if (!strcmp(s, "OnSuspend"))        *out = RegisterWriteOccasion_OnSuspend;
  else if (!strcmp(s, "OnResume"))         *out = RegisterWriteOccasion_OnResume;
  else return err_stringf("Invalid value for %s: %s", "RegisterWriteOccasion", s);
  return e;
}

static Error OverrideTargetOperation_FromJson(OverrideTargetOperation* out, const nx_json* json) {
  const char* s; // NOLINT
  Error e = nx_json_get_str(&s, json);
  if (e) return e;
  else if (!strcmp(s, "Read"))      *out = OverrideTargetOperation_Read;
  else if (!strcmp(s, "Write"))     *out = OverrideTargetOperation_Write;
  else if (!strcmp(s, "ReadWrite")) *out = OverrideTargetOperation_ReadWrite;
  else return err_stringf("Invalid value for %s: %s", "OverrideTargetOperation", s);
  return e;
}

TemperatureAlgorithmType TemperatureAlgorithmType_FromString(const char* s) {
  if (!strcmp(s, "Average")) return TemperatureAlgorithmType_Average;
  if (!strcmp(s, "Min"))     return TemperatureAlgorithmType_Min;
  if (!strcmp(s, "Max"))     return TemperatureAlgorithmType_Max;
  return TemperatureAlgorithmType_Unset;
}

static Error TemperatureAlgorithmType_FromJson(TemperatureAlgorithmType* out, const nx_json* json) {
  const char* s; // NOLINT
  Error e = nx_json_get_str(&s, json);
  if (e) return e;
  TemperatureAlgorithmType a = TemperatureAlgorithmType_FromString(s);
  if (a == TemperatureAlgorithmType_Unset)
    return err_stringf("Invalid value for %s: %s", "TemperatureAlgorithmType", s);
  *out = a;
  return e;
}

static Error EmbeddedControllerType_FromJson(EmbeddedControllerType* out, const nx_json* json) {
  const char* s; // NOLINT
  Error e = nx_json_get_str(&s, json);
  if (e) return e;
  EmbeddedControllerType t = EmbeddedControllerType_FromString(s);
  if (t == EmbeddedControllerType_Unset)
    return err_stringf("Invalid value for %s: %s", "EmbeddedControllerType", s);
  *out = t;
  return e;
}

static Error LuaCode_FromJson(LuaCode* out, const nx_json* json) {
  char* code;

  if (json->type == NX_JSON_STRING) {
    code = Mem_Strdup(json->val.text);
  }
  else if (json->type == NX_JSON_ARRAY) {
    size_t total_len = 0;
    size_t line_len;

    nx_json_for_each(line, json) {
      if (line->type != NX_JSON_STRING)
        return err_string("Array member not a string");

      total_len += strlen(line->val.text) + 1 /* space for '\n' */;
    }

    code = Mem_Malloc(total_len + 1 /* space for '\0' */);
    total_len = 0;

    nx_json_for_each(line, json) {
      line_len = strlen(line->val.text);
      memcpy(code + total_len, line->val.text, line_len);
      total_len += line_len;
      code[total_len++] = '\n';
    }

    code[total_len] = '\0';
  }
  else
    return err_string("Not a string or array of strings");

  out->source = code;
  return Lua_LoadCode(code, &out->function);
}

static Error LuaLibraries_FromJson(bool* out, const nx_json* json) {
  Error e;
  const char* str;
  (void) *out;

  e = nx_json_get_array(json);
  e_check();

  nx_json_for_each(item, json) {
    e = nx_json_get_str(&str, item);
    e_check();

    e = Lua_UseLibrary(str);
    e_check();
  }

  return err_success();
}

EmbeddedControllerType EmbeddedControllerType_FromString(const char* s) {
  if (!strcmp(s, "ec_sys")) {
#if ENABLE_EC_SYS
    return EmbeddedControllerType_ECSysLinux;
#else
ec_sys_disabled:
    Log_Error("EmbeddedControllerType \"ec_sys\" has been disabled at compile time.");
    return EmbeddedControllerType_Unset;
#endif
  }

  if (!strcmp(s, "acpi_ec")) {
#if ENABLE_EC_ACPI
    return EmbeddedControllerType_ECSysLinuxACPI;
#else
ec_acpi_disabled:
    Log_Error("EmbeddedControllerType \"acpi_ec\" has been disabled at compile time.");
    return EmbeddedControllerType_Unset;
#endif
  }

  if (!strcmp(s, "dev_port")) {
#if ENABLE_EC_DEV_PORT
    return EmbeddedControllerType_ECLinux;
#else
ec_dev_port_disabled:
    Log_Error("EmbeddedControllerType \"dev_port\" has been disabled at compile time.");
    return EmbeddedControllerType_Unset;
#endif
  }

  if (!strcmp(s, "dummy")) {
#if ENABLE_EC_DUMMY
    return EmbeddedControllerType_ECDummy;
#else
    Log_Error("EmbeddedControllerType \"dummy\" has been disabled at compile time.");
#endif
  }

  // for older versions of nbfc-linux:
  if (!strcmp(s, "ec_sys_linux")) {
#if ENABLE_EC_SYS
    return EmbeddedControllerType_ECSysLinux;
#else
    goto ec_sys_disabled;
#endif
  }

  if (!strcmp(s, "ec_acpi")) {
#if ENABLE_EC_ACPI
    return EmbeddedControllerType_ECSysLinuxACPI;
#else
    goto ec_acpi_disabled;
#endif
  }

  if (!strcmp(s, "ec_linux")) {
#if ENABLE_EC_DEV_PORT
    return EmbeddedControllerType_ECLinux;
#else
    goto ec_dev_port_disabled;
#endif
  }

  return EmbeddedControllerType_Unset;
}

const char* EmbeddedControllerType_ToString(EmbeddedControllerType t) {
  switch (t) {
  case EmbeddedControllerType_ECSysLinux:     return "ec_sys";
  case EmbeddedControllerType_ECSysLinuxACPI: return "acpi_ec";
  case EmbeddedControllerType_ECLinux:        return "dev_port";
  case EmbeddedControllerType_ECDummy:        return "dummy";
  default: assert(!"Invalid value for EmbeddedControllerType");
  }
  return NULL;
}

const char* TemperatureAlgorithmType_ToString(TemperatureAlgorithmType t) {
  switch (t) {
  case TemperatureAlgorithmType_Average: return "Average";
  case TemperatureAlgorithmType_Min:     return "Min";
  case TemperatureAlgorithmType_Max:     return "Max";
  default: assert(!"Invalid value for TemperatureAlgorithmType");
  }
  return NULL;
}

typedef Error (FromJson_Callback)(void*, const nx_json*);

static Error array_of_FromJson(FromJson_Callback callback, void** v_data, array_size_t* v_size, size_t size, const nx_json* json) {
  Error e = nx_json_get_array(json);
  e_check();

  *v_size = 0;

  // Mem_Malloc(0) returns non-NULL value, so we check for empty array here.
  if (! json->val.children.length) {
    *v_data = NULL;
    return err_success();
  }

  *v_data = Mem_Calloc(json->val.children.length, size);
  nx_json_for_each(child, json) {
    e = callback(((char*) *v_data) + size * *v_size, child);
    // Count the element even if its parse failed: it is zero-initialized and
    // only partially populated, so the matching *_Free() can release it safely.
    *v_size = *v_size + 1;
    e_check();
  }
  return err_success();
}

#define define_array_of_T_FromJson(T) \
static inline Error array_of_##T##_FromJson(array_of(T)* v, const nx_json* json) { \
  return array_of_FromJson((FromJson_Callback*) T ## _FromJson, (void**) &v->data, &v->size, sizeof(T), json); \
}

define_array_of_T_FromJson(str)
define_array_of_T_FromJson(float)
define_array_of_T_FromJson(TemperatureThreshold)
define_array_of_T_FromJson(FanConfiguration)
define_array_of_T_FromJson(FanSpeedPercentageOverride)
define_array_of_T_FromJson(RegisterWriteConfiguration)
define_array_of_T_FromJson(FanInfo)
define_array_of_T_FromJson(FanTemperatureSourceConfig)

// ============================================================================
// Default temperature thresholds
// ============================================================================

static const TemperatureThreshold _Config_DefaultTemperatureThresholds[] = {
  {60,  0,   0, {true, true, true}},
  {63, 48,  10, {true, true, true}},
  {66, 55,  20, {true, true, true}},
  {68, 59,  50, {true, true, true}},
  {71, 63,  70, {true, true, true}},
  {75, 67, 100, {true, true, true}},
};

static const array_of_const(TemperatureThreshold) Config_DefaultTemperatureThresholds = {
  _Config_DefaultTemperatureThresholds,
  ARRAY_SIZE(_Config_DefaultTemperatureThresholds)
};

static const TemperatureThreshold _Config_DefaultLegacyTemperatureThresholds[] = {
  {0,   0,   0, {true, true, true}},
  {60, 48,  10, {true, true, true}},
  {63, 55,  20, {true, true, true}},
  {66, 59,  50, {true, true, true}},
  {68, 63,  70, {true, true, true}},
  {71, 67, 100, {true, true, true}},
};

static const array_of_const(TemperatureThreshold) Config_DefaultLegacyTemperatureThresholds = {
  _Config_DefaultLegacyTemperatureThresholds,
  ARRAY_SIZE(_Config_DefaultLegacyTemperatureThresholds)
};

static void copy_array_of_TemperatureThreshold(
  array_of(TemperatureThreshold)* dest,
  const array_of_const(TemperatureThreshold)* src) {
  dest->size = src->size;
  dest->data = Mem_Calloc(src->size, sizeof(TemperatureThreshold));
  memcpy(dest->data, src->data, src->size * sizeof(TemperatureThreshold));
}

static array_of(FanSpeedPercentageOverride) Config_DefaultFanSpeedPercentageOverrides = {
  NULL,
  0
};

#include "generated/model_config.generated.c"

void ModelConfig_Free(ModelConfig* c) {
  Mem_Free((char*) c->NotebookModel);
  Mem_Free((char*) c->Author);
  Mem_Free((char*) c->Sponsor.Name);
  Mem_Free((char*) c->Sponsor.Description);
  Mem_Free((char*) c->Sponsor.URL);
  Mem_Free((char*) c->Sponsor.BannerURL);

  for_each_array(str*, s, c->FirmwareFingerprint) {
    Mem_Free((char*) *s);
  }

  Mem_Free(c->FirmwareFingerprint.data);

  for_each_array(FanConfiguration*, f, c->FanConfigurations) {
    Mem_Free((char*) f->FanDisplayName);
    Mem_Free((char*) f->ReadAcpiMethod);
    Mem_Free((char*) f->WriteAcpiMethod);
    Mem_Free((char*) f->ResetAcpiMethod);
    Mem_Free((char*) f->ReadLuaCode.source);
    Mem_Free((char*) f->WriteLuaCode.source);
    Mem_Free((char*) f->ResetLuaCode.source);
    Mem_Free(f->TemperatureThresholds.data);
    Mem_Free(f->FanSpeedPercentageOverrides.data);

    for_each_array(str*, s, f->Sensors)
      Mem_Free((char*) *s);
    Mem_Free(f->Sensors.data);
  }

  Mem_Free(c->FanConfigurations.data);

  for_each_array(RegisterWriteConfiguration*, r, c->RegisterWriteConfigurations) {
    Mem_Free((char*) r->AcpiMethod);
    Mem_Free((char*) r->ResetAcpiMethod);
    Mem_Free((char*) r->LuaCode.source);
    Mem_Free((char*) r->ResetLuaCode.source);
    Mem_Free((char*) r->Description);
  }

  Mem_Free(c->RegisterWriteConfigurations.data);

  memset(c, 0, sizeof(*c));
}

// ============================================================================
// Validation code
// ============================================================================
//
// Calls *_ValidateFields on each structure and does some validations
// that cannot be auto-generated.

Error TemperatureThresholds_Validate(
  Trace* trace,
  array_of(TemperatureThreshold)* TemperatureThresholds,
  int CriticalTemperature
)
{
  Error e;
  bool has_0_FanSpeed   = false;
  bool has_100_FanSpeed = false;

  for_each_array(TemperatureThreshold*, t, *TemperatureThresholds) {
    Trace_Push(trace, "TemperatureThresholds[%zu]", PTR_DIFF(t, TemperatureThresholds->data));

    e = TemperatureThreshold_ValidateFields(t);
    e_check();

    has_0_FanSpeed   |= (t->FanSpeed == 0);
    has_100_FanSpeed |= (t->FanSpeed == 100);

    if (t->UpThreshold < t->DownThreshold) {
      e = err_string("UpThreshold cannot be less than DownThreshold");
      return e;
    }

    if (t->UpThreshold > CriticalTemperature) {
      Log_Warn("%s: UpThreshold cannot be greater than CriticalTemperature", trace->buf);
    }

    for_each_array(TemperatureThreshold*, t1, *TemperatureThresholds) {
      if (t != t1 && t->UpThreshold == t1->UpThreshold) {
        e = err_string("Duplicate UpThreshold");
        return e;
      }
    }

    Trace_Pop(trace);
  }

  if (! has_0_FanSpeed)
    Log_Warn("%s: No threshold with FanSpeed == %d found", trace->buf, 0);

  if (! has_100_FanSpeed)
    Log_Warn("%s: No threshold with FanSpeed == %d found", trace->buf, 100);

  return err_success();
}

#define ERR_KEY_CANNOT_BE_USED_WITH(KEY1, KEY2, VALUE) \
  err_stringf("%s: Cannot be used with %s == %s", KEY1, KEY2, VALUE)

static Error RegisterWriteConfiguration_Validate(const RegisterWriteConfiguration* r) {
  const bool AcpiMethod                  = r->isset.AcpiMethod;
  const bool ResetAcpiMethod             = r->isset.ResetAcpiMethod;
  const bool LuaCode                     = r->isset.LuaCode;
  const bool ResetLuaCode                = r->isset.ResetLuaCode;
  const bool Register                    = r->isset.Register;
  const bool Value                       = r->isset.Value;
  const bool ResetValue                  = r->isset.ResetValue;
  const bool ResetRequired               = r->ResetRequired;
  const RegisterWriteMode WriteMode      = r->WriteMode;
  const RegisterWriteMode ResetWriteMode = r->ResetWriteMode;

  if (WriteMode == RegisterWriteMode_Call) {
    if (! AcpiMethod)
      return err_stringf("%s: %s", "AcpiMethod", "Missing option");

    if (LuaCode)
      return ERR_KEY_CANNOT_BE_USED_WITH("LuaCode", "WriteMode", "Call");

    if (Value)
      return ERR_KEY_CANNOT_BE_USED_WITH("Value", "WriteMode", "Call");
  }
  else if (WriteMode == RegisterWriteMode_Lua) {
    if (! LuaCode)
      return err_stringf("%s: %s", "LuaCode", "Missing option");

    if (AcpiMethod)
      return ERR_KEY_CANNOT_BE_USED_WITH("AcpiMethod", "WriteMode", "Lua");

    if (Value)
      return ERR_KEY_CANNOT_BE_USED_WITH("Value", "WriteMode", "Lua");
  }
  else {
    if (! Register)
      return err_stringf("%s: %s", "Register", "Missing option");

    if (! Value)
      return err_stringf("%s: %s", "Value", "Missing option");

    if (AcpiMethod)
      return ERR_KEY_CANNOT_BE_USED_WITH("AcpiMethod", "WriteMode", "Set/And/Or");

    if (LuaCode)
      return ERR_KEY_CANNOT_BE_USED_WITH("LuaCode", "WriteMode", "Set/And/Or");
  }

  if (ResetRequired) {
    if (ResetWriteMode == RegisterWriteMode_Call) {
      if (! ResetAcpiMethod)
        return err_stringf("%s: %s", "ResetAcpiMethod", "Missing option");

      if (ResetLuaCode)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetLuaCode", "ResetWriteMode", "Call");

      if (ResetValue)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetValue", "ResetWriteMode", "Call");
    }
    else if (ResetWriteMode == RegisterWriteMode_Lua) {
      if (! ResetLuaCode)
        return err_stringf("%s: %s", "ResetLuaCode", "Missing option");

      if (ResetAcpiMethod)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetAcpiMethod", "ResetWriteMode", "Lua");

      if (ResetValue)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetValue", "ResetWriteMode", "Lua");
    }
    else {
      if (! Register)
        return err_stringf("%s: %s", "Register", "Missing option");

      if (! ResetValue)
        return err_stringf("%s: %s", "ResetValue", "Missing option");

      if (ResetAcpiMethod)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetAcpiMethod", "ResetWriteMode", "Set/And/Or");

      if (ResetLuaCode)
        return ERR_KEY_CANNOT_BE_USED_WITH("ResetLuaCode", "ResetWriteMode", "Set/And/Or");
    }
  }
  else {
    /* This is actually the right behaviour, but too many old config files
     * have ResetValue set even if ResetRequired is false.
     *
    if (ResetValue)
      return err_string("ResetValue: Cannot be used with ResetRequired == false");
    */

    if (ResetLuaCode)
      return ERR_KEY_CANNOT_BE_USED_WITH("ResetLuaCode", "ResetRequired", "false");

    if (ResetAcpiMethod)
      return ERR_KEY_CANNOT_BE_USED_WITH("ResetAcpiMethod", "ResetRequired", "false");
  }

  const bool WriteMode_Needs_Register = (
    WriteMode == RegisterWriteMode_Set ||
    WriteMode == RegisterWriteMode_And ||
    WriteMode == RegisterWriteMode_Or
  );

  const bool ResetWriteMode_Needs_Register = (
    ResetWriteMode == RegisterWriteMode_Set ||
    ResetWriteMode == RegisterWriteMode_And ||
    ResetWriteMode == RegisterWriteMode_Or
  );

  if (!WriteMode_Needs_Register && !ResetWriteMode_Needs_Register) {
    if (Register)
      return err_string("Register: Cannot be used if both WriteMode == Call/Lua and ResetWriteMode == Call/Lua");
  }

  return err_success();
}

Error ModelConfig_Validate(Trace* trace, ModelConfig* c) {
  Error e;

  e = ModelConfig_ValidateFields(c);
  e_goto(err);

  if (c->isset.Sponsor) {
    Trace_Push(trace, "Sponsor");
    e = Sponsor_ValidateFields(&c->Sponsor);
    e_goto(err);
    Trace_Pop(trace);
  }

  for_each_array(RegisterWriteConfiguration*, r, c->RegisterWriteConfigurations) {
    Trace_Push(trace, "RegisterWriteConfigurations[%zu]", PTR_DIFF(r, c->RegisterWriteConfigurations.data));

    e = RegisterWriteConfiguration_ValidateFields(r);
    e_goto(err);

    e = RegisterWriteConfiguration_Validate(r);
    e_goto(err);

    Trace_Pop(trace);
  }

  for_each_array(FanConfiguration*, f, c->FanConfigurations) {
    Trace_Push(trace, "FanConfigurations[%zu]", PTR_DIFF(f, c->FanConfigurations.data));

    e = FanConfiguration_ValidateFields(f);
    e_goto(err);

    // Add a default FanDisplayName
    if (f->FanDisplayName == NULL) {
      char fan_name[32];
      snprintf(fan_name, sizeof(fan_name), "Fan #%zu", PTR_DIFF(f, c->FanConfigurations.data));
      f->FanDisplayName = Mem_Strdup(fan_name);
    }

    // If ResetRequired is true, ensure that one (and only one) of "FanSpeedResetValue",
    // "ResetAcpiMethod" and "ResetLuaCode" is set
    if (f->ResetRequired) {
      const int reset_group = (
        f->isset.FanSpeedResetValue +
        f->isset.ResetAcpiMethod +
        f->isset.ResetLuaCode
      );

      if (reset_group == 0) {
        e = err_stringf("Missing option: %s or %s or %s", "FanSpeedResetValue", "ResetAcpiMethod", "ResetLuaCode");
        goto err;
      }
      if (reset_group > 1) {
        e = err_stringf("Can only set one of: %s, %s, %s", "FanSpeedResetValue", "ResetAcpiMethod", "ResetLuaCode");
        goto err;
      }
    }
    else {
      /* This is actually the right behaviour, but too many old config files
       * have FanSpeedResetValue set even if ResetRequired is false.
       *
      if (f->isset.FanSpeedResetValue) {
        e = err_string("FanSpeedResetValue: Cannot be used with ResetRequired == false");
        goto err;
      }
       */

      if (f->isset.ResetAcpiMethod) {
        e = err_string("ResetAcpiMethod: Cannot be used with ResetRequired == false");
        goto err;
      }

      if (f->isset.ResetLuaCode) {
        e = err_string("ResetLuaCode: Cannot be used with ResetRequired == false");
        goto err;
      }
    }

    // Ensure that one (and only one) of "WriteRegister", "WriteAcpiMethod" and "WriteLuaCode" is set
    const int write_group = (
      f->isset.WriteRegister +
      f->isset.WriteAcpiMethod +
      f->isset.WriteLuaCode
    );

    if (write_group == 0) {
      e = err_stringf("Missing option: %s or %s or %s", "WriteRegister", "WriteAcpiMethod", "WriteLuaCode");
      goto err;
    }
    if (write_group > 1) {
      e = err_stringf("Can only set one of: %s, %s, %s", "WriteRegister", "WriteAcpiMethod", "WriteLuaCode");
      goto err;
    }

    // Ensure that one (and only one) of "ReadRegister", "ReadAcpiMethod" and "ReadLuaCode" is set
    const int read_group = (
      f->isset.ReadRegister +
      f->isset.ReadAcpiMethod +
      f->isset.ReadLuaCode
    );

    if (read_group == 0) {
      e = err_stringf("Missing option: %s or %s or %s", "ReadRegister", "ReadAcpiMethod", "ReadLuaCode");
      goto err;
    }
    if (read_group > 1) {
      e = err_stringf("Can only set one of: %s, %s, %s", "ReadRegister", "ReadAcpiMethod", "ReadLuaCode");
      goto err;
    }

    if (f->MinSpeedValue == f->MaxSpeedValue) {
      e = err_stringf("%s and %s cannot be the same", "MinSpeedValue", "MaxSpeedValue");
      goto err;
    }

    if (f->IndependentReadMinMaxValues) {
      if (! f->isset.MinSpeedValueRead) {
        e = err_stringf("%s: %s", "MinSpeedValueRead", "Missing option");
        goto err;
      }

      if (! f->isset.MaxSpeedValueRead) {
        e = err_stringf("%s: %s", "MaxSpeedValueRead", "Missing option");
        goto err;
      }

      if (f->MinSpeedValueRead == f->MaxSpeedValueRead) {
        e = err_stringf("%s and %s cannot be the same", "MinSpeedValueRead", "MaxSpeedValueRead");
        goto err;
      }
    }

    for_each_array(FanSpeedPercentageOverride* , o, f->FanSpeedPercentageOverrides) {
      Trace_Push(trace, "FanSpeedPercentageOverrides[%zu]", PTR_DIFF(o, f->FanSpeedPercentageOverrides.data));

      e = FanSpeedPercentageOverride_ValidateFields(o);
      e_goto(err);

      Trace_Pop(trace);
    }

    if (! f->TemperatureThresholds.size) {
      if (c->LegacyTemperatureThresholdsBehaviour)
        copy_array_of_TemperatureThreshold(
          &f->TemperatureThresholds,
          &Config_DefaultLegacyTemperatureThresholds
        );
      else
        copy_array_of_TemperatureThreshold(
          &f->TemperatureThresholds,
          &Config_DefaultTemperatureThresholds
        );
    }

    // FanConfiguration.CriticalTemperature overrides ModelConfig.CriticalTemperature
    int criticalTemperature = c->CriticalTemperature;
    if (f->isset.CriticalTemperature)
      criticalTemperature = f->CriticalTemperature;

    e = TemperatureThresholds_Validate(trace, &f->TemperatureThresholds, criticalTemperature);
    e_goto(err);

    Trace_Pop(trace);
  }

  return err_success();

err:
  if (trace->stack_size)
    return err_chain_string(e, trace->buf);
  else
    return e;
}

Error ModelConfig_FromFile(ModelConfig* config, const char* file) {
  Error e;
  char* file_content = Buffer_Get(NBFC_MAX_FILE_SIZE);
  const nx_json* js = NULL;

  e = nx_json_parse_file(&js, file_content, NBFC_MAX_FILE_SIZE, file);
  if (e)
    goto err;

  e = ModelConfig_FromJson(config, js);
  if (e)
    goto err;

  if (config->isset.LuaInitCode) {
    e = Lua_CallNoResult(config->LuaInitCode.function, 0);
    if (e) {
      e = err_chain_string(e, "LuaInitCode");
      goto err;
    }
  }

err:
  nx_json_free(js);
  Buffer_Release(file_content, NBFC_MAX_FILE_SIZE);
  return e;
}

Error ModelConfig_FindAndLoad(ModelConfig* config, char* resolved, const char* file) {
  // Try as path (only if it contains a slash)
  snprintf(resolved, PATH_MAX, "%s", file);
  if (strchr(file, '/') && File_Exists(file))
    return ModelConfig_FromFile(config, file);

  // Try NBFC_MODEL_CONFIGS_DIR_MUTABLE (without additional ".json")
  snprintf(resolved, PATH_MAX, "%s/%s", NBFC_MODEL_CONFIGS_DIR_MUTABLE, file);
  if (File_Exists(resolved))
    return ModelConfig_FromFile(config, resolved);

  // Try NBFC_MODEL_CONFIGS_DIR_MUTABLE (with additional ".json")
  snprintf(resolved, PATH_MAX, "%s/%s.json", NBFC_MODEL_CONFIGS_DIR_MUTABLE, file);
  if (File_Exists(resolved))
    return ModelConfig_FromFile(config, resolved);

  // Try NBFC_MODEL_CONFIGS_DIR (without additional ".json")
  snprintf(resolved, PATH_MAX, "%s/%s", NBFC_MODEL_CONFIGS_DIR, file);
  if (File_Exists(resolved))
    return ModelConfig_FromFile(config, resolved);

  // Try NBFC_MODEL_CONFIGS_DIR (with additional ".json")
  snprintf(resolved, PATH_MAX, "%s/%s.json", NBFC_MODEL_CONFIGS_DIR, file);
  return ModelConfig_FromFile(config, resolved);
}
