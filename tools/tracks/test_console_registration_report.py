"""Synthetic diagnostic records; these tests establish no engine behavior."""
import csv
from pathlib import Path
import tempfile
import unittest

import console_bindings as c
import console_registration_report as report


class RegistrationReport(unittest.TestCase):
    def test_folded_owner_output_does_not_depend_on_decode_iteration_order(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            def write(path, rows):
                target=root/path
                target.parent.mkdir(parents=True,exist_ok=True)
                with target.open('w',newline='') as stream:
                    writer=csv.DictWriter(stream,list(rows[0]),lineterminator='\n')
                    writer.writeheader();writer.writerows(rows)
            cause='generated handler needs an instruction proof for this macro/type'
            write('tools/tracks/fixtures/console-registration-baseline.csv',
                  [dict(address='0x1',accepted='0',cause=cause)])
            write('docs/tracks/client/console-registration.csv',
                  [dict(address='0x1',kind='hook',accepted='0',cause=cause,owners='Fixture.a;Fixture.b')])
            bindings=[]
            for member in ('a','b'):
                bindings.append(dict(image=c.CLIENT,console_name='Fixture.'+member,
                    initializer='0x10',instance='0x20',constructor='0x30',vtable='0x40',
                    type=0,min_args=0,max_args=0,dynamic=0,access=2,category=0,
                    return_type='void',argument_types=(),slots=';'.join(['0x1']*len(c.SLOTS))))
            sites=[dict(prefix='fixture',name=member,file='Code/Fixture.cpp',line=n+1,
                macro='BF2_CONSOLE_METHOD_0_STATIC_ACTIVE',args=[member,'target','true','tag'])
                for n,member in enumerate(('a','b'))]
            before=report.generate(root,bindings,sites,{})
            after=report.generate(root,list(reversed(bindings)),list(reversed(sites)),{})
            self.assertEqual(before,after)

    def test_custom_source_candidates_are_ordered_by_path(self):
        paths={'Code/BF2/Scene/Object/ToolObject/ModuleToolObject.cpp':'m_functionName = "probe";',
               'Code/BF2/IO/Module.cpp':'m_functionName = "probe";'}
        before=report.source_options('Console.probe',[],paths)
        after=report.source_options('Console.probe',[],dict(reversed(list(paths.items()))))
        self.assertEqual(before,after)


if __name__=='__main__':
    unittest.main()
