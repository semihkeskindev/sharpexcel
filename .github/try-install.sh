#!/bin/sh
# Follows the installation steps of the README in an empty project; install.yml runs it on several systems.
# The package comes from this checkout instead of from GitHub. The arguments are put in front of the command
# that installs the extension: "try-install.sh sudo".
set -eux

package=$(cd "$(dirname "$0")/.." && pwd)
cd "$(mktemp -d)"
echo '{}' > composer.json
composer config repositories.sharpexcel "{\"type\": \"path\", \"url\": \"$package\", \"options\": {\"symlink\": false}}"
composer require --no-interaction --no-progress 'semihkeskindev/sharpexcel:*@dev'
"$@" vendor/bin/sharpexcel-install --enable

php -m | grep sharpexcel
php -r '
    require "vendor/autoload.php";
    $workbook = new PHPExcel();
    $workbook->getActiveSheet()->fromArray([["Tea", 120, 45.5, "=B1*C1"]]);
    PHPExcel_IOFactory::createWriter($workbook, "Excel2007")->save("sales.xlsx");
    $result = PHPExcel_IOFactory::load("sales.xlsx")->getActiveSheet()->getCell("D1")->getCalculatedValue();
    echo "PHP ", PHP_VERSION, " calculated ", var_export($result, true), "\n";
    exit($result === 5460.0 ? 0 : 1);
'
