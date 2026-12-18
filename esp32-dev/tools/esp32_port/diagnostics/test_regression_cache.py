"""Exact reuse and fail-closed tests using local synthetic evidence only."""
import json, pathlib, tempfile, unittest
from unittest.mock import patch
import regression_cache as c

class CacheTest(unittest.TestCase):
    def test_reuse(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp); out=root/'out';out.mkdir();cache=root/'cache';cache.mkdir()
            name='machine_integration';command=['python','test.py'];log='Command: fixture\nPASS\n'
            o=dict(repository='drinnird/Gaggia',branch='refs/heads/esp32-firmware',commit='a'*40,run='123',attempt='1')
            key='a'*64;record=dict(status='PASS',command=command,origin=o,log=log,log_sha256=c.sha(log.encode()))
            obj=dict(key=key,records={n:dict(record) for n in c.ALLOW})
            file=cache/'evidence.json';file.write_text(json.dumps(obj))
            with patch.object(c,'eligible',return_value=True),patch.object(c,'fingerprint',return_value=key),patch.object(c,'origin',return_value=o),patch.dict(c.os.environ,{'GAGGIA_CACHE_KEY':'gaggia-host-regression-v1-'+key}):
                e=c.Evidence(root,cache,out);s=e.reuse(name,command);self.assertEqual(s['execution'],'REUSED_VERIFIED');self.assertEqual((out/s['log']).read_text(),log)
                self.assertIsNone(e.reuse('sdk_compile',command));self.assertIsNone(e.reuse('web_session_regressions',command));self.assertIsNone(e.reuse(name,['different']))
                self.assertIsNone(c.Evidence(root,cache,out,True).reuse(name,command))
                self.assertEqual(e.finish([s],False)['fresh_count'],0);self.assertEqual(json.loads(file.read_text()),obj)
                for field,value in [('status','FAIL'),('log','changed'),('origin',dict(o,branch='refs/pull/1/merge')),('command',None)]:
                    bad=json.loads(json.dumps(obj));bad['records'][name][field]=value;file.write_text(json.dumps(bad));self.assertIsNone(c.Evidence(root,cache,out).reuse(name,command))
                file.write_text(json.dumps(dict(obj,key='b'*64)));self.assertIsNone(c.Evidence(root,cache,out).reuse(name,command))
                file.write_text(json.dumps(obj));file.unlink();self.assertIsNone(c.Evidence(root,cache,out).reuse(name,command))
                e=c.Evidence(root,cache,out)
                steps=[]
                for n in c.ALLOW:
                    (out/(n+'.txt')).write_text(log);s=dict(name=n,status='PASS',log=n+'.txt');steps.append(s);e.capture(n,command,s)
                e.finish(steps,True);self.assertTrue(file.exists());self.assertIsNotNone(c.Evidence(root,cache,out).reuse(name,command))
                with patch.dict(c.os.environ,{'GAGGIA_CACHE_KEY':'wrong'}):self.assertIsNone(c.Evidence(root,cache,out).reuse(name,command))
    def test_source_change(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=pathlib.Path(tmp);f=root/'src.cpp';f.write_text('one');key=c.source_key(root)
            b=root/c.PORT/'runtime_bench/src/main.cpp';b.parent.mkdir(parents=True);b.write_text('bench');self.assertEqual(c.source_key(root),key)
            f.write_text('two');self.assertNotEqual(c.source_key(root),key)
            f.write_text('one');(root/'new.cpp').write_text('new');self.assertNotEqual(c.source_key(root),key)
    def test_ineligible(self):
        with patch.object(c,'eligible',return_value=False):
            self.assertIsNone(c.Evidence(None,pathlib.Path('/not-used'),None).key)
if __name__=='__main__':unittest.main()
