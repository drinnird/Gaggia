"""Independent host reference for Gen 3 JSON intake. No executable profile or GPIO API.

Wire field presence, exact decimal numbers and unresolved zero sentinels survive
conversion. This module cannot authorize a brew, even after screening.
"""
from dataclasses import dataclass, fields, is_dataclass
from decimal import Decimal
from enum import Enum
from hashlib import sha256
from typing import Optional, Tuple
import unicodedata
from preflight import parse_untrusted_json, Rejected

MAX_PHASES = 32  # provisional host resource limit, not an operating limit
U32_MAX = 2**32 - 1
Num = Optional[Decimal]

class PhaseType(str, Enum):
    FLOW = 'FLOW'
    PRESSURE = 'PRESSURE'
    MANUAL = 'MANUAL'

class Curve(str, Enum):
    INSTANT = 'INSTANT'
    LINEAR = 'LINEAR'
    EASE_IN = 'EASE_IN'
    EASE_OUT = 'EASE_OUT'
    EASE_IN_OUT = 'EASE_IN_OUT'

@dataclass(frozen=True)
class Transition:
    start: Num  # None = absent; zero preserved, never resolved as auto here
    end: Decimal  # literal zero is valid for e.g. flow soak
    curve: Curve
    time_ms: Optional[int]
    volume_wire: Num  # raw source value; units/semantics unqualified

@dataclass(frozen=True)
class PhaseStops:
    time_ms: Optional[int]
    pressure_above_bar: Num
    pressure_below_bar: Num
    flow_above_ml_s: Num
    flow_below_ml_s: Num
    weight_g: Num
    water_in_phase_ml: Num

@dataclass(frozen=True)
class GlobalStops:
    time_ms: Optional[int]
    weight_g: Num
    water_ml: Num
    switch_to_manual_pressure: Optional[bool]
    switch_to_manual_flow: Optional[bool]

@dataclass(frozen=True)
class Recipe:
    coffee_in_g: Num
    coffee_out_g: Num
    ratio: Num

@dataclass(frozen=True)
class Phase:
    name: Optional[str]
    type: PhaseType
    target: Optional[Transition]
    restriction: Num  # opposite dimension: FLOW -> bar, PRESSURE -> mL/s
    stops: PhaseStops
    water_temperature_c: Num
    skip: Optional[bool]

@dataclass(frozen=True)
class ProfilePreview:
    name: str
    water_temperature_c: Decimal
    phases: Tuple[Phase, ...]
    global_stops: GlobalStops
    recipe: Recipe
    source_sha256: str
    issues: Tuple[str, ...]
    # Source id deliberately NOT retained as a local identity.
    @property
    def executable(self):
        return False


def fail(path, reason):
    # Paths are programmer-authored or bounded numeric indexes; no user data echoed.
    raise Rejected(f'{path}: {reason}')


def obj(value, allowed, path):
    if type(value) is not dict:
        fail(path, 'expected object')
    if value.keys() - set(allowed.split()):
        fail(path, 'unknown field')
    return value


def nested(parent, key, allowed, path):
    return obj(parent.get(key, {}), allowed, path)


def number(d, key, path, *, required=False):
    if key not in d:
        if required:
            fail(path, 'required number missing')
        return None
    v = d[key]
    if type(v) not in (int, Decimal):
        fail(path, 'expected JSON number')
    v = Decimal(v)
    if not v.is_finite() or v < 0 or v > 2**53-1:
        fail(path, 'nonnegative bounded number required')
    return v


def uint32(d, key, path):
    v = number(d, key, path)
    if v is None:
        return None
    if v > U32_MAX or v != v.to_integral_value():
        fail(path, 'expected uint32 integer')
    return int(v)


def boolean(d, key, path):
    if key not in d:
        return None
    if type(d[key]) is not bool:
        fail(path, 'expected boolean')
    return d[key]


def name(d, key, path, required=False):
    if key not in d:
        if required:
            fail(path, 'name required')
        return None
    v = d[key]
    if type(v) is not str or len(v.encode('utf-8')) > 128:
        fail(path, 'expected bounded text')
    if any(unicodedata.category(c).startswith('C') for c in v):
        fail(path, 'control or formatting characters prohibited')
    if required and not v.strip():
        fail(path, 'empty name')
    # Display as text only; do NOT concatenate into HTML, Nextion commands or paths.
    return v


def enum(d, key, cls, path):
    v = d.get(key)
    if type(v) is not str:
        fail(path, 'expected enum string')
    try:
        return cls(v)
    except ValueError:
        fail(path, 'unsupported enum')


def transition(d, path):
    d = obj(d, 'start end curve time volume', path)
    return Transition(number(d, 'start', path+'.start'),
                      number(d, 'end', path+'.end', required=True),
                      enum(d, 'curve', Curve, path+'.curve'),
                      uint32(d, 'time', path+'.time'),
                      number(d, 'volume', path+'.volume'))


def phase(d, i):
    p = f'phases[{i}]'
    d = obj(d, 'name type target restriction stopConditions waterTemperature skip', p)
    kind = enum(d, 'type', PhaseType, p+'.type')
    if 'target' not in d and kind is not PhaseType.MANUAL:
        fail(p+'.target', 'target required')
    t = transition(d['target'], p+'.target') if 'target' in d else None
    s = nested(d, 'stopConditions', 'time pressureAbove pressureBelow flowAbove flowBelow weight waterPumpedInPhase', p+'.stopConditions')
    stops = PhaseStops(uint32(s, 'time', p+'.stopConditions.time'),
        *(number(s, k, p+'.stopConditions.'+k) for k in ('pressureAbove','pressureBelow','flowAbove','flowBelow','weight','waterPumpedInPhase')))
    return Phase(name(d, 'name', p+'.name'), kind, t,
                 number(d,'restriction',p+'.restriction'), stops,
                 number(d,'waterTemperature',p+'.waterTemperature'),
                 boolean(d,'skip',p+'.skip'))


def positive(v):
    return v is not None and v > 0


def parse_profile_preview(data: bytes) -> ProfilePreview:
    d = obj(parse_untrusted_json(data), 'name phases globalStopConditions waterTemperature recipe id', 'profile')
    n = name(d, 'name', 'profile.name', required=True)
    temp = number(d, 'waterTemperature', 'profile.waterTemperature', required=True)
    if not positive(temp):
        fail('profile.waterTemperature', 'explicit positive brew temperature required')
    uint32(d, 'id', 'profile.id')  # validate but never trust identity from upload
    arr = d.get('phases')
    if type(arr) is not list or not 1 <= len(arr) <= MAX_PHASES:
        fail('profile.phases', 'expected bounded nonempty phase list')
    phases = tuple(phase(p,i) for i,p in enumerate(arr))
    if all(p.skip is True for p in phases):
        fail('profile.phases', 'all phases skipped')
    g = nested(d,'globalStopConditions','time weight waterPumped switchToManualPressureCtrl switchToManuaFlowCtrl','globalStopConditions')
    glob = GlobalStops(uint32(g,'time','globalStopConditions.time'),
        number(g,'weight','globalStopConditions.weight'),number(g,'waterPumped','globalStopConditions.waterPumped'),
        boolean(g,'switchToManualPressureCtrl','globalStopConditions.switchToManualPressureCtrl'),
        boolean(g,'switchToManuaFlowCtrl','globalStopConditions.switchToManuaFlowCtrl'))
    r = nested(d,'recipe','coffeeIn coffeeOut ratio','recipe')
    recipe = Recipe(*(number(r,k,'recipe.'+k) for k in ('coffeeIn','coffeeOut','ratio')))
    issues = ['machine_limits_and_runtime_not_qualified','zero_and_missing_sentinel_semantics_not_qualified',
              'predictive_weight_onset_not_qualified']
    if glob.switch_to_manual_pressure or glob.switch_to_manual_flow:
        issues.append('global_manual_transition_not_supported')
    if positive(glob.weight_g) or any(positive(p.stops.weight_g) for p in phases):
        issues.append('weight_termination_not_qualified')
    if not any(positive(v) for v in (glob.time_ms, glob.weight_g, glob.water_ml)):
        issues.append('no_explicit_global_numeric_stop')
    for i,p in enumerate(phases):
        prefix=f'phase_{i}_'
        if p.skip is True:
            issues.append(prefix+'skip_mapping_not_qualified')
        if p.type is PhaseType.MANUAL:
            issues.append(prefix+'manual_not_supported')
        if positive(p.water_temperature_c):
            issues.append(prefix+'temperature_override_not_qualified')
        if p.target:
            if positive(p.target.volume_wire):
                issues.append(prefix+'volume_transition_not_qualified')
            if p.target.curve is not Curve.INSTANT and not positive(p.target.time_ms) and not positive(p.target.volume_wire):
                issues.append(prefix+'ramp_duration_unresolved')
            if p.target.curve is not Curve.INSTANT and not positive(p.target.start):
                issues.append(prefix+'ramp_start_unresolved')
        if not any(positive(getattr(p.stops,f.name)) for f in fields(p.stops)):
            issues.append(prefix+'no_explicit_numeric_stop')
    return ProfilePreview(n,temp,phases,glob,recipe,sha256(data).hexdigest(),tuple(issues))

@dataclass(frozen=True)
class ScreeningLimits:
    """Trusted host test policy; NO default or production limits provided here.

    Never construct this from the profile or an untrusted API request.
    """
    min_temp_c: Decimal
    max_temp_c: Decimal
    max_pressure_bar: Decimal
    max_flow_ml_s: Decimal
    max_shot_ms: int
    max_water_ml: Decimal
    max_weight_g: Decimal
    max_dose_g: Decimal
    max_ratio: Decimal

    def __post_init__(self):
        for f in fields(self):
            v=getattr(self,f.name)
            if f.name == 'max_shot_ms':
                if type(v) is not int or not 0 < v <= U32_MAX:
                    fail('policy','invalid time limit')
            elif type(v) is not Decimal or not v.is_finite() or not 0 < v <= 2**53-1:
                fail('policy','invalid numeric limit')
        if self.min_temp_c > self.max_temp_c:
            fail('policy','invalid temperature range')


def screen_preview(data: bytes, policy: ScreeningLimits) -> ProfilePreview:
    """Reparse original bytes; no bypass through caller-crafted typed models.
    Checks numeric ranges only, not safe execution. Always returns preview only.
    """
    if type(policy) is not ScreeningLimits:
        fail('policy','trusted screening policy required')
    preview = parse_profile_preview(data)
    def upper(v, cap, p):
        if v is not None and v > cap:
            fail(p,'exceeds screening limit')
    def temperature(v,p):
        if positive(v) and not policy.min_temp_c <= v <= policy.max_temp_c:
            fail(p,'outside screening temperature range')
    temperature(preview.water_temperature_c,'profile.waterTemperature')
    g=preview.global_stops
    upper(g.time_ms,policy.max_shot_ms,'globalStopConditions.time')
    upper(g.weight_g,policy.max_weight_g,'globalStopConditions.weight')
    upper(g.water_ml,policy.max_water_ml,'globalStopConditions.waterPumped')
    if g.switch_to_manual_pressure or g.switch_to_manual_flow:
        fail('globalStopConditions','manual transition unsupported by screening')
    upper(preview.recipe.coffee_in_g,policy.max_dose_g,'recipe.coffeeIn')
    upper(preview.recipe.coffee_out_g,policy.max_weight_g,'recipe.coffeeOut')
    upper(preview.recipe.ratio,policy.max_ratio,'recipe.ratio')
    for i,p in enumerate(preview.phases):
        path=f'phases[{i}]'
        if p.type is PhaseType.MANUAL:
            fail(path,'manual phase unsupported by screening')
        cap=policy.max_flow_ml_s if p.type is PhaseType.FLOW else policy.max_pressure_bar
        restriction_cap=policy.max_pressure_bar if p.type is PhaseType.FLOW else policy.max_flow_ml_s
        if p.target:
            upper(p.target.start,cap,path+'.target.start')
            upper(p.target.end,cap,path+'.target.end')
            upper(p.target.time_ms,policy.max_shot_ms,path+'.target.time')
            if positive(p.target.volume_wire):
                fail(path+'.target.volume','volume transition units and semantics unqualified')
        upper(p.restriction,restriction_cap,path+'.restriction')
        temperature(p.water_temperature_c,path+'.waterTemperature')
        s=p.stops
        for v,c,k in ((s.time_ms,policy.max_shot_ms,'time'),(s.pressure_above_bar,policy.max_pressure_bar,'pressureAbove'),(s.pressure_below_bar,policy.max_pressure_bar,'pressureBelow'),(s.flow_above_ml_s,policy.max_flow_ml_s,'flowAbove'),(s.flow_below_ml_s,policy.max_flow_ml_s,'flowBelow'),(s.weight_g,policy.max_weight_g,'weight'),(s.water_in_phase_ml,policy.max_water_ml,'waterPumpedInPhase')):
            upper(v,c,path+'.stopConditions.'+k)
    return preview


def preview_dict(value):
    """JSON-safe diagnostic representation, NOT an import/export wire schema.
    Exact decimals are strings; None is distinct from zero. Never HTML markup.
    """
    if isinstance(value, Enum):
        return value.value
    if isinstance(value, Decimal):
        return str(value)
    if is_dataclass(value):
        result={f.name:preview_dict(getattr(value,f.name)) for f in fields(value)}
        if isinstance(value, ProfilePreview):
            result['schema']='gaggia-host-preview-v1'
            result['executable']=False
        return result
    if isinstance(value, tuple):
        return [preview_dict(v) for v in value]
    return value
