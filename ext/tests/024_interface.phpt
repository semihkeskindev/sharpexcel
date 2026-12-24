--TEST--
Interface: what the extension declares is what sharpexcel.stub.php describes
--SKIPIF--
<?php if (!extension_loaded('sharpexcel')) die('skip sharpexcel is not loaded'); ?>
--FILE--
<?php
// The stub is valid PHP: the same classes and functions in another namespace, with empty bodies.
$stub = file_get_contents(__DIR__ . '/../sharpexcel.stub.php');
eval('?>' . strtr($stub, ['namespace SharpExcel' => 'namespace Stub', '= UNKNOWN' => "= ''"]));

function describe(ReflectionFunctionAbstract $function): string
{
    // PHP 7 uses arginfo without types and default values.
    $typed = PHP_VERSION_ID >= 80000;
    $parameters = [];
    foreach ($function->getParameters() as $p) {
        $text = ($p->isPassedByReference() ? '&' : '') . ($p->isVariadic() ? '...' : '') . $p->getName() . ($p->isOptional() ? '?' : '');
        if ($typed) {
            $text = $p->getType() . ' ' . $text . ($p->isDefaultValueAvailable() ? '=' . var_export($p->getDefaultValue(), true) : '');
        }
        $parameters[] = $text;
    }

    return ($function instanceof ReflectionMethod ? implode(' ', Reflection::getModifierNames($function->getModifiers())) . ' ' : '')
        . $function->getName() . '(' . implode(', ', $parameters) . ')' . ($typed ? ': ' . $function->getReturnType() : '');
}

function interfaceOf(string $namespace, array $classes, array $functions): array
{
    $lines = [];
    foreach ($functions as $function) {
        $lines[] = describe(new ReflectionFunction($function));
    }
    foreach ($classes as $name) {
        $class = new ReflectionClass($name);
        $parent = $class->getParentClass();
        $lines[] = ($class->isFinal() ? 'final ' : '') . "class $name" . ($parent ? ' extends ' . $parent->getName() : '');
        foreach ($class->getMethods() as $method) {
            if ($method->class === $class->getName()) {
                $lines[] = "$name::" . describe($method);
            }
        }
    }
    $lines = str_ireplace("$namespace\\", '', $lines);
    sort($lines);

    return $lines;
}

$extension = new ReflectionExtension('sharpexcel');
$native = interfaceOf('SharpExcel', $extension->getClassNames(), array_keys($extension->getFunctions()));
$described = interfaceOf(
    'Stub',
    array_values(array_filter(get_declared_classes(), function ($name) { return strpos($name, 'Stub\\') === 0; })),
    array_filter(get_defined_functions()['user'], function ($name) { return strpos($name, 'stub\\') === 0; })
);
foreach (array_diff($described, $native) as $line) {
    echo "only in the stub: $line\n";
}
foreach (array_diff($native, $described) as $line) {
    echo "only in the extension: $line\n";
}
var_dump(count($native) === count($described), count($native) > 60);
echo implode("\n", array_keys($extension->getConstants())), "\n";
?>
--EXPECT--
bool(true)
bool(true)
SharpExcel\VERSION
