#!/usr/bin/env python3
"""Generate reviewed_local_config.h from explicit local engineering review.

The supplied JSON template is deliberately incomplete. No fixture values,
calibration evidence or output authorization are inferred by this tool.
The firmware revalidates all cross-field limits, records and approvals at boot.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path

# The legacy baseline is applied by legacyStartupDefaults() in the target.
# All fields here are independent reviewed overrides, not test fixtures.
FIELDS = {
    'machine': {
        'policy.minTemperature': 'f', 'policy.maxTemperature': 'f',
        'policy.minPressure': 'f', 'policy.maxPressure': 'f',
        'policy.maxTempAge': 'u', 'policy.maxPressureAge': 'u',
        'policy.maxControlGap': 'u', 'policy.maxLease': 'u', 'policy.maxSession': 'u',
        'calibration.minPressure': 'f', 'calibration.maxPressure': 'f',
        'flowPeriod': 'u', 'maxFlowInterval': 'u', 'recoveryUs': 'u',
        'phaseLimits.pressure': 'f', 'phaseLimits.flow': 'f',
        'phaseLimits.weight': 'f', 'phaseLimits.water': 'f',
        'phaseLimits.timeMs': 'u32', 'phaseLimits.temperatureMin': 'f',
        'phaseLimits.temperatureMax': 'f', 'fill.maxPressure': 'f',
        'thermal.maxSteamPressure': 'f', 'thermal.activeSteamPressure': 'f',
        'thermal.passiveSteamPressure': 'f', 'thermal.steamTimeoutUs': 'u',
    },
    'delivery': {
        'fit.minReference': 'd', 'fit.maxReference': 'd', 'fit.minSpan': 'd',
        'fit.maxAbsoluteError': 'd', 'fit.maxRelativeError': 'd',
        'maxIntervalUs': 'u', 'maxPressureAgeUs': 'u', 'minClicks': 'u',
        'minPressureSpan': 'd', 'maxZeroFlowShift': 'd',
    },
}
ADAPTIVE_FIELDS = {**dict.fromkeys(('routineBar','closeBar','guardBar','guardClearBar','maxVentTemp','readyBand'), 'f'),
    **dict.fromkeys(('readyHoldUs','pulseUs','settleUs'), 'u'), 'maxAttempts':'u32'}
PUMP_FIELDS = {**dict.fromkeys(("edgeRate", "primeDemand"), "u32"),
    **dict.fromkeys(("primeClicks", "hardClicks", "stageUs", "primeUs", "sampleUs", "settleUs", "waitUs", "sessionUs", "evidence.minClicks", "evidence.maxClicks", "evidence.maxRunUs", "evidence.maxIntervalUs", "evidence.maxPressureAgeUs"), "u"),
    **dict.fromkeys(("maxTemperature", "referencePressure"), "f"),
    **dict.fromkeys(("evidence."+k for k in ("lowPressure", "highPressure", "minMl", "maxMl", "maxRelativeUncertainty", "minFactor", "maxFactor", "minKnotSpacing", "maxRateSpread", "maxRepeatSpread", "maxMeanError", "maxError")), "d")}
# Null on a factory-only startup means inherit a source-defined preference
# or constrain the factory model domain independently of physical policy. This does
# not populate physical limits, timing leases, or evidence. Explicit values
# remain supported, including older fully specified manifests.
FACTORY_INHERITED_FIELDS = frozenset({
    'calibration.minPressure', 'calibration.maxPressure', 'flowPeriod',
    'phaseLimits.pressure', 'phaseLimits.flow', 'phaseLimits.weight',
    'phaseLimits.water', 'phaseLimits.timeMs', 'phaseLimits.temperatureMin',
    'phaseLimits.temperatureMax', 'thermal.activeSteamPressure',
    'thermal.passiveSteamPressure', 'thermal.steamTimeoutUs',
})
EVIDENCE = (
    'nativeProtectionReviewed', 'resetAndElectricalVerified',
    'timerAndCacheOffVerified', 'independentThermalPressureVerified',
    'controllerCalibrationVerified', 'localAuthorized', 'exclusiveCapture',
    'outputsInhibited', 'independentReference', 'matchedIntervals',
    'reviewedForController',
)


def template():
    return {'schema': 1, **{k: dict.fromkeys(v) for k, v in FIELDS.items()},
            'deliverySource': None, 'runtimeCalibration': None, 'automatedPump': None, 'adaptiveRelief': None, 'reviewConfirmed': False, 'reviewEvidence': dict.fromkeys(EVIDENCE)}


def require(ok, message):
    if not ok:
        raise ValueError(message)


def literal(value, kind, name):
    if kind in ('u', 'u32'):
        require(type(value) is int and 0 < value <= (2**32-1 if kind == 'u32' else 2**64-1),
                f'{name}: reviewed positive integer required')
        return str(value) + ('u' if kind == 'u32' else 'ULL')
    require(type(value) in (int, float) and math.isfinite(value) and abs(value) <= 1e9,
            f'{name}: reviewed finite numeric value required')
    text = format(float(value), '.17g')
    if not any(c in text for c in '.eE'):
        text += '.0'
    return text + ('f' if kind == 'f' else '')


def generate(doc):
    require(type(doc) is dict and doc.get('schema') == 1 and (set(template())-{'runtimeCalibration','automatedPump','adaptiveRelief','delivery'} <= set(doc) <= set(template())), 'Invalid reviewed configuration schema')
    lines = ['#pragma once', '// Generated from explicit local review. Not a qualification certificate.',
             'inline bool loadReviewedLocalConfig(gaggia::target::MachineSettings& c,',
             '    gaggia::target::Pcbv3aOutputApproval& output, gaggia::target::DeliveryBootInput& delivery){']
    require(doc['deliverySource'] in ('stored', 'local-import', 'factory'), 'Select stored, local-import or factory')
    if doc['deliverySource'] == 'factory':
        lines.append('    c=gaggia::target::factoryPlatformDefaults();')
    refs = doc['reviewEvidence']
    require(type(refs) is dict and set(EVIDENCE[:5]) <= set(refs) <= set(EVIDENCE), 'Missing or unknown platform review evidence field')
    # The old six-run GFD1 import is separate from the nominal model and the
    # automated Quick/Advanced pump wizard. On a fresh factory build its
    # policy and evidence can both be absent; partial reviews are rejected.
    measured_refs = EVIDENCE[5:10]
    legacy_delivery = doc['deliverySource'] != 'factory' or any(refs.get(k) is not None for k in measured_refs)
    if not legacy_delivery:
        values=doc.get('delivery', {})
        require(type(values) is dict and set(values) <= set(FIELDS['delivery']) and all(v is None for v in values.values()), 'Factory-only delivery policy must be empty or supplied with a complete measured-delivery review')
    else:
        require('delivery' in doc and set(refs)==set(EVIDENCE), 'Measured-delivery policy and evidence required')
    for section, fields in FIELDS.items():
        if section == 'delivery' and not legacy_delivery:
            continue
        values = doc[section]
        inherited = FACTORY_INHERITED_FIELDS if section == 'machine' and doc['deliverySource'] == 'factory' else frozenset()
        require(type(values) is dict and set(fields)-inherited <= set(values) <= set(fields), f'{section}: missing or unknown field')
        for field, kind in fields.items():
            target = ('c.' if section == 'machine' else 'delivery.review.policy.') + field
            if section == 'machine' and doc['deliverySource'] == 'factory' and values.get(field) is None and field in FACTORY_INHERITED_FIELDS:
                # Source defaults already loaded in factoryPlatformDefaults().
                # The model domain is bounded independently of physical pressure;
                # the program duration cannot exceed its session bound.
                if field == 'calibration.minPressure':
                    lines.append('    c.calibration.minPressure=c.policy.minPressure;')
                elif field == 'calibration.maxPressure':
                    lines.append('    c.calibration.maxPressure=std::min(c.policy.maxPressure,gaggia::target::FactoryNominalModelMaxBar);')
                elif field == 'phaseLimits.timeMs':
                    lines.append('    c.phaseLimits.timeMs=uint32_t(std::min<uint64_t>(c.phaseLimits.timeMs,c.policy.maxSession/1000ULL));')
                continue
            lines.append(f'    {target}={literal(values[field], kind, section+"."+field)};')
    ar=doc.get('adaptiveRelief')
    if ar is not None:
        require(type(ar) is dict and set(ar)==set(ADAPTIVE_FIELDS)|{'reviewReference'}, 'All adaptive relief reviewed fields required')
        ref=ar['reviewReference'];require(isinstance(ref,str) and 1<=len(ref.strip())<=256 and not any(ord(c)<32 for c in ref),'Actual adaptive relief review required')
        for field,kind in ADAPTIVE_FIELDS.items():lines.append(f'    c.adaptiveRelief.{field}={literal(ar[field],kind,"adaptiveRelief."+field)};')
        lines += ['    c.adaptiveRelief.enabled=true;', '    c.adaptiveRelief.warningUs=3000000ULL;']
        require(0<=ar['closeBar']<ar['routineBar']<=ar['guardClearBar']<ar['guardBar']<doc['machine']['policy.maxPressure'], 'Invalid adaptive relief pressure thresholds')
        require(0<ar['maxVentTemp']<=100 and ar['readyBand']>=0, 'Invalid adaptive relief temperature thresholds')
    require(doc['reviewConfirmed'] is True, 'Explicit local reviewer confirmation required')
    for key in EVIDENCE:
        if not legacy_delivery and (key in measured_refs or key == 'reviewedForController'):
            continue
        ref = refs[key]
        require(isinstance(ref, str) and 1 <= len(ref.strip()) <= 256 and not any(ord(c)<32 for c in ref),
                f'{key}: actual review/evidence reference required')
        # Do not insert untrusted text into C++ source. Bind review manifest by hash.
    lines += [f'    output.{name}=true;' for name in EVIDENCE[:5]]
    if legacy_delivery:
        lines += [f'    delivery.review.evidencePermit.local.{name}=true;' for name in EVIDENCE[5:8]]
        lines += [f'    delivery.review.evidencePermit.{name}=true;' for name in EVIDENCE[8:10]]
    lines += ['    delivery.review.reviewedForController=true;',
              '    delivery.review.requireUsableDomain=true;',
              '    delivery.useLocalImport=' + ('true;' if doc['deliverySource']=='local-import' else 'false;'),
              '    delivery.allowFactoryBaseline=' + ('true;' if doc['deliverySource']=='factory' else 'false;'),
              '    return gaggia::target::reviewedStartupConsistent(c)&&output.allowed()&&delivery.startupAllowed()&&(!delivery.allowFactoryBaseline||gaggia::target::usablePumpDomain(c.calibration));', '}', '']
    rc=doc.get('runtimeCalibration')
    lines += ['#define GAGGIA_REVIEWED_RECALIBRATION 1','inline bool loadReviewedRuntimeCalibration(gaggia::target::RuntimeCalibrationPolicy& out){','    out={};']
    if rc is not None:
        require(type(rc) is dict and set(rc)=={'pressure','temperature','pump','reviewReference'}, 'Invalid recalibration section')
        ref=rc['reviewReference'];require(isinstance(ref,str) and 1<=len(ref.strip())<=256 and not any(ord(c)<32 for c in ref),'Actual reference procedure review required')
        require(type(rc['pump']) is bool and (not rc['pump'] or doc['deliverySource'] in ('stored','factory')),'Runtime pump recalibration requires stored or factory delivery startup source')
        require(not rc['pump'] or legacy_delivery, 'Legacy six-run recalibration requires a complete measured-delivery review; use automatedPump for Quick/Advanced calibration')
        fields=('minReferenceSpan','minInteriorFraction','minSlope','maxSlope','maxResidual','maxAbsOffset')
        for sensor in ('pressure','temperature'):
            q=rc[sensor]
            if q is None:continue
            require(type(q) is dict and set(q)==set(fields),sensor+': all reviewed fit limits required')
            vals=[literal(q[k],'d',sensor+'.'+k) for k in fields]
            require(q['minReferenceSpan']>0 and 0<q['minInteriorFraction']<=.5 and 0<q['minSlope']<=q['maxSlope'] and q['maxResidual']>=0 and q['maxAbsOffset']>=0,sensor+': invalid fit limits')
            lines.append('    out.'+sensor+'={'+','.join(vals)+'};')
        lines += ['    out.reviewed=true;', '    out.pump='+('true;' if rc['pump'] else 'false;'), '    return out.valid();','}']
    else:lines += ['    return true;','}']
    ap=doc.get('automatedPump')
    if ap is not None:
        # Local-import now restores an accepted journal first, and only imports on an empty journal.
        # Retain existing explicit caps for older manifests. A compact manifest
        # may omit both duplicate ceilings; derive a conservative cap from
        # the physical activation rate and existing proposed 1500-click bound.
        optional_counts={'hardClicks','evidence.maxClicks'}
        required=set(PUMP_FIELDS)|{'demands','reviewReference','estimatorReference'}
        require(type(ap) is dict and required-optional_counts-({'edgeRate'} if doc['deliverySource']=='factory' else set())<=set(ap)<=required,'All automated pump reviewed fields required')
        ap=dict(ap)
        edge=ap.get('edgeRate',0)
        require(type(edge) is int and (edge in (50,60,100,120) or (edge==0 and doc['deliverySource']=='factory')), 'Invalid activation rate')
        ap['edgeRate']=edge
        if not optional_counts<=set(ap):
            require(not (optional_counts&set(ap)), 'Specify both activation ceilings or omit both')
            stage=ap['stageUs']
            require(type(stage) is int and 0<stage<=2**64-1,'Invalid stage duration')
            hz=60 if not edge else edge if edge<=60 else edge//2
            ap['hardClicks']=ap['evidence.maxClicks']=min(1500,(stage*hz+999999)//1000000+1)
        for key in ('reviewReference','estimatorReference'):
            ref=ap[key];require(isinstance(ref,str) and 1<=len(ref.strip())<=256 and not any(ord(c)<32 for c in ref),key+': actual review reference required')
        require(type(ap['demands']) is list and len(ap['demands'])==3 and all(type(v) is int for v in ap['demands']) and 0<ap['demands'][0]<ap['demands'][1]<ap['demands'][2]<=100,'Three reviewed ordered pump demands required')
        lines += ['#define GAGGIA_REVIEWED_AUTOMATED_PUMP 1','inline bool loadReviewedPumpWizard(gaggia::target::wizard::OperationalPumpPolicy& out){','    out={};']
        for field,kind in PUMP_FIELDS.items():
            value='0u' if field=='edgeRate' and not edge else literal(ap[field],kind,"automatedPump."+field)
            lines.append(f'    out.{field}={value};')
        lines += ['    out.demands={'+','.join(literal(v,'u32','demand') for v in ap['demands'])+'};','    out.reviewed=true;out.estimatorReviewed=true;return true;','}']
    # Review references are explicit inputs, not verified by this generator.
    digest = hashlib.sha256(json.dumps(doc, sort_keys=True, separators=(',',':')).encode()).hexdigest()
    lines.insert(2, '// Review manifest SHA256: ' + digest)
    return '\n'.join(lines)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest='action', required=True)
    t = sub.add_parser('template'); t.add_argument('output', type=Path)
    g = sub.add_parser('generate'); g.add_argument('review', type=Path); g.add_argument('output', type=Path)
    a = p.parse_args()
    try:
        text = json.dumps(template(), indent=2)+'\n' if a.action=='template' else generate(json.loads(a.review.read_text()))
        with a.output.open('x', encoding='utf-8') as f:
            f.write(text)
        print('Created', a.output, '(not a hardware qualification; review and source-lock before building).')
    except (OSError, ValueError, TypeError, KeyError, OverflowError) as e:
        p.exit(1, 'Configuration rejected: '+str(e)+'\n')

if __name__ == '__main__':
    main()
