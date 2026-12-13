#include "SubsetFromSelectionPlugin.h"
#include "SubsetFromSelectionTransformationDialogs.h"

#include <ManiVaultStudio/StreamedPointData.h>

#include <QDebug>

#include <cstdint>
#include <exception>
#include <random>
#include <unordered_map>
#include <utility>
#include <vector>

Q_PLUGIN_METADATA(IID "studio.manivault.SubsetFromSelectionPlugin")

const QMap<SubsetFromSelectionPlugin::Type, QString> SubsetFromSelectionPlugin::types = {
    {SubsetFromSelectionPlugin::Type::Simple, "Create subset"},
    {SubsetFromSelectionPlugin::Type::Extended, "Create subset with extended options"}};

namespace
{
/** Restores dataset editability when a transformation exits or throws. */
template <typename DatasetType> class DatasetLockGuard
{
public:
    explicit DatasetLockGuard(DatasetType dataset)
        : _dataset(std::move(dataset)), _wasLocked(_dataset.isValid() && _dataset->isLocked())
    {
        if (_dataset.isValid())
            _dataset->setLocked(true);
    }

    ~DatasetLockGuard()
    {
        if (_dataset.isValid())
            _dataset->setLocked(_wasLocked);
    }

    DatasetLockGuard(const DatasetLockGuard&) = delete;
    DatasetLockGuard& operator=(const DatasetLockGuard&) = delete;

private:
    DatasetType _dataset;
    bool _wasLocked;
};

/** Ensures background task state is finalized after success or failure. */
template <typename TaskType> class TaskCompletionGuard
{
public:
    explicit TaskCompletionGuard(TaskType& task) : _task(task)
    {
    }

    ~TaskCompletionGuard()
    {
        _task.setProgress(1.0f);
        _task.setFinished();
    }

    TaskCompletionGuard(const TaskCompletionGuard&) = delete;
    TaskCompletionGuard& operator=(const TaskCompletionGuard&) = delete;

private:
    TaskType& _task;
};

std::vector<std::uint64_t> toRowIds(const std::vector<std::uint32_t>& selectionIndices)
{
    return std::vector<std::uint64_t>(selectionIndices.begin(), selectionIndices.end());
}
} // namespace

SubsetFromSelectionPlugin::SubsetFromSelectionPlugin(const mv::plugin::PluginFactory* factory)
    : TransformationPlugin(factory), _type(Type::Simple)
{
}

void SubsetFromSelectionPlugin::transform()
{
    if (getInputDatasets().isEmpty())
        return;

    SubsetOptions options{false, true};
    if (_type == Type::Extended)
    {
        TransformationDialog dialog;
        if (dialog.exec() != QDialog::Accepted)
            return;
        options = dialog.getOptions();
    }
    else if (_type != Type::Simple)
    {
        return;
    }

    for (mv::Dataset<Points> points : getInputDatasets())
    {
        if (!points.isValid())
            continue;

        if (points->getSelectionIndices().empty())
        {
            qWarning() << "No points selected for dataset:" << points->getGuiName();
            continue;
        }

        auto& datasetTask = points->getTask();
        datasetTask.setName("Transforming");
        datasetTask.setRunning();
        datasetTask.setProgressDescription(QString("%1 transformation").arg(getTypeName(_type)));
        datasetTask.setProgress(0.0f);
        TaskCompletionGuard taskCompletion(datasetTask);
        DatasetLockGuard lock(points);

        try
        {
            if (options.includeChildren)
            {
                createSubsetWithChildren(points);
            }
            else if (_type == Type::Simple || options.createSubsetAsChild)
            {
                // Native subsets retain ManiVault's lazy subset representation.
                points->createSubsetFromSelection(points->getGuiName() + "_Subset", points);
            }
            else
            {
                points->createSubsetFromSelection(points->getGuiName() + "_Subset");
            }

            points.setProperty("Last transformed by", getName());
        }
        catch (const std::exception& exception)
        {
            qWarning() << "Failed to create point subset:" << exception.what();
            datasetTask.setProgressDescription("Failed to create subset");
        }
    }
}

void SubsetFromSelectionPlugin::createSubsetWithChildren(mv::Dataset<Points>& inputPointsDataset)
{
    if (!inputPointsDataset.isValid())
    {
        qWarning() << "Invalid input dataset for SubsetFromSelectionPlugin";
        return;
    }

    const auto childDatasets = inputPointsDataset->getChildren();
    const auto fullInputPointsDataset = inputPointsDataset->getFullDataset<Points>();
    if (!fullInputPointsDataset.isValid())
    {
        qWarning() << "Unable to resolve full input dataset for SubsetFromSelectionPlugin";
        return;
    }

    const auto numDimensions = fullInputPointsDataset->getNumDimensions();
    const auto dimensionNames = inputPointsDataset->getDimensionNames();
    const auto selectionIndices = inputPointsDataset->getSelectionIndices();
    if (selectionIndices.empty())
    {
        qWarning() << "No points selected for dataset: " + inputPointsDataset->getGuiName();
        return;
    }
    const auto selectedRowIds = toRowIds(selectionIndices);

    // Read selected rows from the full dataset: selection indices address its storage,
    // including when the transformation was invoked on a subset.
    std::vector<float> subsetPointsData;
    mv::streamed_point_data::copyRows(fullInputPointsDataset, subsetPointsData, selectedRowIds);

    // Build the selected parent points first; derived children use it as their parent.
    const QString subsetName = inputPointsDataset->getGuiName() + "_Subset";
    mv::Dataset<Points> subsetPointsDataset = mv::data().createDataset("Points", subsetName);
    mv::events().notifyDatasetAdded(subsetPointsDataset);

    subsetPointsDataset->setData(std::move(subsetPointsData), numDimensions);
    subsetPointsDataset->setDimensionNames(dimensionNames);

    mv::Datasets datasetsToNotify{subsetPointsDataset};

    // Map each original selected row to the row it occupies in the subset.
    std::unordered_map<std::uint32_t, std::size_t> subsetIndexByOriginalIndex;
    subsetIndexByOriginalIndex.reserve(selectionIndices.size());
    for (std::size_t subsetIndex = 0; subsetIndex < selectionIndices.size(); ++subsetIndex)
        subsetIndexByOriginalIndex.emplace(selectionIndices[subsetIndex], subsetIndex);

    for (const mv::Dataset<Clusters>& child : childDatasets)
    {
        if (child->getDataType() == PointType)
        {
            mv::Dataset<Points> fullChildPoints = child->getFullDataset<Points>();
            if (!fullChildPoints.isValid())
                continue;

            if (fullChildPoints->getNumPoints() != fullInputPointsDataset->getNumPoints())
            {
                qWarning() << "Skipping point child with a row count that does not match the input dataset:"
                           << child->getGuiName();
                continue;
            }

            DatasetLockGuard childLock(fullChildPoints);

            std::vector<float> childPointsData;
            try
            {
                mv::streamed_point_data::copyRows(fullChildPoints, childPointsData, selectedRowIds);
            }
            catch (const std::exception& exception)
            {
                qWarning() << "Skipping point child that could not be streamed:" << child->getGuiName()
                           << exception.what();
                continue;
            }

            mv::Dataset<Points> subsetChildPoints =
                mv::data().createDerivedDataset(child->getGuiName(), subsetPointsDataset);
            mv::events().notifyDatasetAdded(subsetChildPoints);

            const auto childNumDimensions = fullChildPoints->getNumDimensions();
            subsetChildPoints->setData(std::move(childPointsData), childNumDimensions);
            subsetChildPoints->setDimensionNames(fullChildPoints->getDimensionNames());
            datasetsToNotify.push_back(subsetChildPoints);
        }
        else if (child->getDataType() == ClusterType)
        {
            mv::Dataset<Clusters> fullChildClusters = child->getFullDataset<Clusters>();
            if (!fullChildClusters.isValid())
                continue;

            DatasetLockGuard childLock(fullChildClusters);
            mv::Dataset<Clusters> subsetChildClusters =
                mv::data().createDataset("Cluster", child->getGuiName(), subsetPointsDataset);
            mv::events().notifyDatasetAdded(subsetChildClusters);

            // Keep only selected members in each cluster and translate their row indices.
            for (const auto& cluster : fullChildClusters->getClusters())
            {
                std::vector<std::seed_seq::result_type> remappedIndices;
                for (const auto originalIndex : cluster.getIndices())
                {
                    if (const auto selected = subsetIndexByOriginalIndex.find(originalIndex);
                        selected != subsetIndexByOriginalIndex.end())
                        remappedIndices.push_back(static_cast<std::seed_seq::result_type>(selected->second));
                }

                auto remappedCluster = cluster;
                remappedCluster.setIndices(remappedIndices);
                if (remappedCluster.getIndices().empty())
                    continue;

                subsetChildClusters->addCluster(remappedCluster);
            }

            datasetsToNotify.push_back(subsetChildClusters);
        }
    }

    // Notify only after all parent and child data has been populated.
    for (const auto& dataset : datasetsToNotify)
        mv::events().notifyDatasetDataChanged(dataset);
}

SubsetFromSelectionPlugin::Type SubsetFromSelectionPlugin::getType() const
{
    return _type;
}

void SubsetFromSelectionPlugin::setType(const Type& type)
{
    if (type == _type)
        return;

    _type = type;
}

QString SubsetFromSelectionPlugin::getTypeName(const Type& type)
{
    return types[type];
}

SubsetFromSelectionPluginFactory::SubsetFromSelectionPluginFactory()
{
    getPluginMetadata().setDescription("SubsetFromSelectionPlugin");
    getPluginMetadata().setSummary("This plugin creates a subset from a point dataset.");
    getPluginMetadata().setCopyrightHolder({"BioVault (Biomedical Visual Analytics Unit LUMC - TU Delft)"});
    getPluginMetadata().setAuthors({});
    getPluginMetadata().setOrganizations({{"LUMC", "Leiden University Medical Center", "https://www.lumc.nl/en/"},
                                          {"TU Delft", "Delft university of technology", "https://www.tudelft.nl/"}});
    getPluginMetadata().setLicenseText(
        "This plugin is distributed under the [LGPL v3.0](https://www.gnu.org/licenses/lgpl-3.0.en.html) license.");
}

SubsetFromSelectionPlugin* SubsetFromSelectionPluginFactory::produce()
{
    return new SubsetFromSelectionPlugin(this);
}

mv::DataTypes SubsetFromSelectionPluginFactory::supportedDataTypes() const
{
    mv::DataTypes supportedTypes;
    supportedTypes.append(PointType);
    return supportedTypes;
}

mv::gui::PluginTriggerActions SubsetFromSelectionPluginFactory::getPluginTriggerActions(
    const mv::Datasets& datasets) const
{
    mv::gui::PluginTriggerActions pluginTriggerActions;
    const auto numberOfDatasets = datasets.count();

    if (mv::plugin::PluginFactory::areAllDatasetsOfTheSameType(datasets, PointType) && numberOfDatasets >= 1 &&
        datasets.first()->getDataType() == PointType)
    {
        const auto addPluginTriggerAction =
            [this, &pluginTriggerActions, datasets](const SubsetFromSelectionPlugin::Type& type)
        {
            const auto typeName = SubsetFromSelectionPlugin::getTypeName(type);
            auto* pluginTriggerAction =
                new mv::gui::PluginTriggerAction(const_cast<SubsetFromSelectionPluginFactory*>(this), this,
                                                 QString("SubsetFromSelection/%1").arg(typeName),
                                                 QString("Perform %1 data transformation").arg(typeName), icon(),
                                                 [this, datasets, type](mv::gui::PluginTriggerAction&)
                                                 {
                                                     auto* pluginInstance = dynamic_cast<SubsetFromSelectionPlugin*>(
                                                         mv::plugins().requestPlugin(getKind()));
                                                     pluginInstance->setInputDatasets(datasets);
                                                     pluginInstance->setType(type);
                                                     pluginInstance->transform();
                                                 });

            pluginTriggerActions << pluginTriggerAction;
        };

        addPluginTriggerAction(SubsetFromSelectionPlugin::Type::Simple);
        addPluginTriggerAction(SubsetFromSelectionPlugin::Type::Extended);
    }

    return pluginTriggerActions;
}
